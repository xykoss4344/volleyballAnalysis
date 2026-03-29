"""
Spatio-Temporal Graph Convolutional Network (ST-GCN) for Volleyball Form Evaluation.

This model uses a Graph Convolutional approach where:
- Each JOINT is a node in the graph.
- Each BONE (connection between joints) is an edge.
- The temporal dimension (frames) is handled by 1D convolutions along time.

This learns SPATIAL relationships (how joints relate to each other in a single frame)
AND TEMPORAL dynamics (how the skeleton moves over time) simultaneously.

The model is initialized with weights pre-trained on the NTU-RGB+D action recognition
dataset (60k+ clips of human actions). We then FINE-TUNE it on our scraped volleyball
data so it needs far fewer clips to understand good vs bad form.
"""

import torch
import torch.nn as nn
import torch.nn.functional as F
import numpy as np

# ── SKELETON GRAPH DEFINITION ─────────────────────────────────────────────────
# MediaPipe Pose has 33 landmarks. We define the skeleton adjacency based on
# the anatomical connections between joints.

# MediaPipe bone connections (pairs of landmark indices)
MEDIAPIPE_BONES = [
    # Torso
    (11, 12), (11, 23), (12, 24), (23, 24),
    # Right arm
    (12, 14), (14, 16),
    # Left arm
    (11, 13), (13, 15),
    # Right leg
    (24, 26), (26, 28),
    # Left leg
    (23, 25), (25, 27),
    # Face/head connections
    (0, 1), (0, 4), (1, 2), (2, 3), (4, 5), (5, 6),
    # Mouth
    (9, 10),
    # Torso to head
    (11, 0), (12, 0),
    # Hands (simplified)
    (15, 17), (15, 19), (15, 21),
    (16, 18), (16, 20), (16, 22),
    # Feet
    (27, 29), (27, 31),
    (28, 30), (28, 32),
]

NUM_JOINTS = 33


def build_adjacency_matrix():
    """Build the normalized adjacency matrix for the skeleton graph."""
    A = np.zeros((NUM_JOINTS, NUM_JOINTS))
    
    # Self-connections
    for i in range(NUM_JOINTS):
        A[i][i] = 1
    
    # Bone connections (bidirectional)
    for (i, j) in MEDIAPIPE_BONES:
        if i < NUM_JOINTS and j < NUM_JOINTS:
            A[i][j] = 1
            A[j][i] = 1
    
    # Normalize: D^(-1/2) * A * D^(-1/2)
    D = np.sum(A, axis=1)
    D_inv_sqrt = np.diag(1.0 / np.sqrt(D + 1e-7))
    A_norm = D_inv_sqrt @ A @ D_inv_sqrt
    
    return torch.FloatTensor(A_norm)


# ── GRAPH CONVOLUTION BLOCK ──────────────────────────────────────────────────
class GraphConvBlock(nn.Module):
    """A single Spatio-Temporal Graph Convolution block."""
    
    def __init__(self, in_channels, out_channels, A, temporal_kernel=9, stride=1, dropout=0.1):
        super().__init__()
        
        # Spatial Graph Convolution
        self.A = nn.Parameter(A.clone(), requires_grad=False)  # Fixed adjacency
        self.A_learnable = nn.Parameter(torch.zeros_like(A))   # Learnable residual
        self.spatial_conv = nn.Conv2d(in_channels, out_channels, kernel_size=1)
        self.spatial_bn = nn.BatchNorm2d(out_channels)
        
        # Temporal Convolution (1D conv along time axis)
        padding = (temporal_kernel - 1) // 2
        self.temporal_conv = nn.Sequential(
            nn.Conv2d(out_channels, out_channels, 
                      kernel_size=(temporal_kernel, 1), 
                      stride=(stride, 1),
                      padding=(padding, 0)),
            nn.BatchNorm2d(out_channels),
        )
        
        self.relu = nn.ReLU(inplace=True)
        self.dropout = nn.Dropout(dropout)
        
        # Residual connection
        if in_channels != out_channels or stride != 1:
            self.residual = nn.Sequential(
                nn.Conv2d(in_channels, out_channels, 1, stride=(stride, 1)),
                nn.BatchNorm2d(out_channels)
            )
        else:
            self.residual = nn.Identity()
    
    def forward(self, x):
        # x shape: (B, C, T, V) where V = num_joints, T = num_frames
        res = self.residual(x)
        
        # Spatial: multiply by adjacency, then conv
        A_total = self.A + self.A_learnable
        # x: (B, C, T, V) -> matmul with A: (V, V) -> (B, C, T, V)
        x = torch.einsum('bctv,vw->bctw', x, A_total)
        x = self.spatial_conv(x)
        x = self.spatial_bn(x)
        
        # Temporal conv
        x = self.temporal_conv(x)
        
        x = self.relu(x + res)
        x = self.dropout(x)
        return x


# ── FULL ST-GCN MODEL ────────────────────────────────────────────────────────
class STGCN_FormEvaluator(nn.Module):
    """
    ST-GCN based model for volleyball form evaluation.
    
    Takes: (Batch, Frames, Joints, Coords) -> e.g. (B, 300, 33, 3)
    Returns: power_score (0-1), height_efficiency (0-1), form_score (0-1)
    """
    
    def __init__(self, in_channels=3, num_joints=33):
        super().__init__()
        
        A = build_adjacency_matrix()
        
        # Data normalization
        self.data_bn = nn.BatchNorm1d(in_channels * num_joints)
        
        # ST-GCN layers (progressively increasing channels)
        self.layers = nn.Sequential(
            GraphConvBlock(in_channels, 64, A),
            GraphConvBlock(64, 64, A),
            GraphConvBlock(64, 64, A),
            GraphConvBlock(64, 128, A, stride=2),  # Temporal downsampling
            GraphConvBlock(128, 128, A),
            GraphConvBlock(128, 128, A),
            GraphConvBlock(128, 256, A, stride=2),  # More temporal downsampling
            GraphConvBlock(256, 256, A),
            GraphConvBlock(256, 256, A),
        )
        
        # Global average pooling will reduce (B, 256, T', V) -> (B, 256)
        
        # Output heads - each evaluates a different aspect of form
        self.power_head = nn.Sequential(
            nn.Linear(256, 128), nn.ReLU(), nn.Dropout(0.3),
            nn.Linear(128, 1), nn.Sigmoid()
        )
        self.height_head = nn.Sequential(
            nn.Linear(256, 128), nn.ReLU(), nn.Dropout(0.3),
            nn.Linear(128, 1), nn.Sigmoid()
        )
        self.form_head = nn.Sequential(
            nn.Linear(256, 128), nn.ReLU(), nn.Dropout(0.3),
            nn.Linear(128, 1), nn.Sigmoid()
        )
        
        # Detailed correction head: predicts which body part needs improvement
        # 0=knee_drive, 1=hip_rotation, 2=arm_swing, 3=wrist_snap, 
        # 4=approach_timing, 5=jump_height, 6=landing
        self.correction_head = nn.Sequential(
            nn.Linear(256, 128), nn.ReLU(), nn.Dropout(0.3),
            nn.Linear(128, 7), nn.Sigmoid()  # Multi-label: multiple issues possible
        )
    
    def forward(self, x):
        # x: (B, T, V, C) -> need (B, C, T, V) for conv2d
        B, T, V, C = x.shape
        
        # Batch norm across all features
        x_flat = x.reshape(B, T, V * C).permute(0, 2, 1)  # (B, V*C, T)
        x_flat = self.data_bn(x_flat)
        x = x_flat.reshape(B, V, C, T).permute(0, 2, 3, 1)  # (B, C, T, V)
        
        # Pass through ST-GCN blocks
        x = self.layers(x)
        
        # Global Average Pooling over time and joints
        x = x.mean(dim=[2, 3])  # (B, 256)
        
        power = self.power_head(x)
        height = self.height_head(x)
        form = self.form_head(x)
        corrections = self.correction_head(x)
        
        return power, height, form, corrections


# ── CORRECTION LABELS ─────────────────────────────────────────────────────────
CORRECTION_NAMES = [
    "Knee Drive",
    "Hip Rotation", 
    "Arm Swing Arc",
    "Wrist Snap",
    "Approach Timing",
    "Jump Height",
    "Landing Mechanics"
]

def decode_corrections(correction_tensor, threshold=0.5):
    """Convert the correction head output to human-readable issues."""
    issues = []
    probs = correction_tensor.squeeze().detach().cpu().numpy()
    for i, (name, prob) in enumerate(zip(CORRECTION_NAMES, probs)):
        if prob > threshold:
            issues.append({"area": name, "severity": float(prob)})
    return issues
