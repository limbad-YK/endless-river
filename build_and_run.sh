#!/bin/bash
#echo "Installing dependencies..."
#sudo dnf install -y cmake gcc-c++ make alsa-lib-devel mesa-libGL-devel libX11-devel libXrandr-devel libXi-devel libXcursor-devel libXinerama-devel wayland-devel libxkbcommon-devel

echo "Building the game..."
mkdir -p build
cd build
cmake -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ..
make

echo "Running the game..."
./BoatGame
