#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <vector>
#include <cmath>
#include <iostream>

namespace py = pybind11;

// Define a simple struct to hold our 3D points
struct Point3D {
    double x;
    double y;
    double z;
    double visibility;
};

// Define a struct for frame data
struct FrameData {
    int frame_idx;
    double timestamp_ms;
    std::vector<Point3D> landmarks;
};

// Calculate distance between two 3D points
double calculate_distance(const Point3D& p1, const Point3D& p2) {
    return std::sqrt(std::pow(p1.x - p2.x, 2) + std::pow(p1.y - p2.y, 2) + std::pow(p1.z - p2.z, 2));
}

// Calculate 3D angle between three points (p1, p2, p3) where p2 is the vertex
double calculate_angle(const Point3D& p1, const Point3D& p2, const Point3D& p3) {
    // Vector p2 -> p1
    double v1x = p1.x - p2.x;
    double v1y = p1.y - p2.y;
    double v1z = p1.z - p2.z;
    
    // Vector p2 -> p3
    double v2x = p3.x - p2.x;
    double v2y = p3.y - p2.y;
    double v2z = p3.z - p2.z;
    
    // Dot product
    double dot = (v1x * v2x) + (v1y * v2y) + (v1z * v2z);
    
    // Magnitudes
    double mag1 = std::sqrt((v1x*v1x) + (v1y*v1y) + (v1z*v1z));
    double mag2 = std::sqrt((v2x*v2x) + (v2y*v2y) + (v2z*v2z));
    
    if (mag1 * mag2 == 0) return 0.0;
    
    // Angle in degrees
    return std::acos(dot / (mag1 * mag2)) * (180.0 / 3.14159265358979323846);
}

// Extract specific angles from a sequence of frames
// For Volleyball: Knee bend (hip, knee, ankle), Elbow extension (shoulder, elbow, wrist)
// MediaPipe Landmark IDs:
// Hip (23, 24), Knee (25, 26), Ankle (27, 28)
// Shoulder (11, 12), Elbow (13, 14), Wrist (15, 16)
std::vector<double> extract_knee_angles(const std::vector<FrameData>& sequence, bool right_side = true) {
    std::vector<double> angles;
    int hip_idx = right_side ? 24 : 23;
    int knee_idx = right_side ? 26 : 25;
    int ankle_idx = right_side ? 28 : 27;

    for (const auto& frame : sequence) {
        if (frame.landmarks.size() > ankle_idx) {
            double angle = calculate_angle(
                frame.landmarks[hip_idx], 
                frame.landmarks[knee_idx], 
                frame.landmarks[ankle_idx]
            );
            angles.push_back(angle);
        } else {
            angles.push_back(0.0);
        }
    }
    return angles;
}

// Basic implementation of Dynamic Time Warping (DTW) distance between two 1D sequences
double dtw_distance(const std::vector<double>& s1, const std::vector<double>& s2) {
    int n = s1.size();
    int m = s2.size();
    
    if (n == 0 || m == 0) return -1.0;

    std::vector<std::vector<double>> dtw(n + 1, std::vector<double>(m + 1, std::numeric_limits<double>::infinity()));
    dtw[0][0] = 0;

    for (int i = 1; i <= n; ++i) {
        for (int j = 1; j <= m; ++j) {
            double cost = std::abs(s1[i-1] - s2[j-1]);
            dtw[i][j] = cost + std::min({dtw[i-1][j], dtw[i][j-1], dtw[i-1][j-1]});
        }
    }
    return dtw[n][m];
}

// Module definition
PYBIND11_MODULE(cpp_analyzer, m) {
    m.doc() = "C++ Analyzer Core for Volleyball Analysis"; // optional module docstring

    py::class_<Point3D>(m, "Point3D")
        .def(py::init<>())
        .def_readwrite("x", &Point3D::x)
        .def_readwrite("y", &Point3D::y)
        .def_readwrite("z", &Point3D::z)
        .def_readwrite("visibility", &Point3D::visibility);

    py::class_<FrameData>(m, "FrameData")
        .def(py::init<>())
        .def_readwrite("frame_idx", &FrameData::frame_idx)
        .def_readwrite("timestamp_ms", &FrameData::timestamp_ms)
        .def_readwrite("landmarks", &FrameData::landmarks);

    m.def("calculate_angle", &calculate_angle, "Calculate 3D angle between 3 points");
    m.def("extract_knee_angles", &extract_knee_angles, "Extract knee angles over time");
    m.def("dtw_distance", &dtw_distance, "Calculate DTW distance between two series");
}
