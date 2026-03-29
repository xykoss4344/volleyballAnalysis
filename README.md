# Volleyball Analysis C++ Application

This repository contains a full Custom Neural Network pipeline and a C++ desktop application for analyzing volleyball form.

## Architecture
1. **`ml_pipeline/`**: Python scripts to extract 3D human pose landmarks from raw MP4 video clips, build a training dataset, and train a custom PyTorch Neural Network to evaluate form and power loss. The trained model is exported as `form_evaluator.onnx`.
2. **`cpp_app/`**: A high-performance native C++ application that decodes video using OpenCV, infers the ONNX model using ONNX Runtime, and displays the analysis in a 3D GUI.

## Getting Started

### 1. Build the Dataset & Train the Model
If you want to train the model on your own clips of professional players:
1. Place professional and amateur `.mp4` clips inside `ml_pipeline/raw_clips`.
2. Run the dataset builder:
   ```bash
   cd ml_pipeline
   venv\Scripts\activate
   python build_dataset.py
   ```
3. Train the model and export to ONNX:
   ```bash
   python train_model.py
   ```
   *Note: A synthetic `form_evaluator.onnx` has already been generated so you can test the C++ app immediately.*

### 2. Compile the C++ Application
To compile the C++ application on Windows, you will need **CMake** and **Visual Studio (MSVC)**.

1. Install [vcpkg](https://vcpkg.io/) (the C++ package manager) to get the dependencies safely:
   ```bash
   git clone https://github.com/microsoft/vcpkg.git
   .\vcpkg\bootstrap-vcpkg.bat
   .\vcpkg\vcpkg install opencv imgui onnxruntime
   ```

2. Generate the CMake project:
   ```bash
   cd cpp_app
   mkdir build && cd build
   cmake .. -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake
   ```

3. Build and Run:
   ```bash
   cmake --build . --config Release
   .\Release\volleyball_analysis.exe path_to_your_video.mp4
   ```
