#!/bin/bash

# Auto-build script for OrayOS-Tiny
# Builds firmware for all configurations found in defconfig/

set -e

RELEASE_DIR="release"
DEFCONFIG_DIR="defconfig"

# Create release directory
mkdir -p "$RELEASE_DIR"

# Check if defconfig directory exists
if [ ! -d "$DEFCONFIG_DIR" ]; then
    echo "Error: $DEFCONFIG_DIR directory not found!"
    exit 1
fi

# Find all config files
CONFIGS=$(find "$DEFCONFIG_DIR" -name "*_config")

if [ -z "$CONFIGS" ]; then
    echo "No config files found in $DEFCONFIG_DIR"
    exit 0
fi

for conf in $CONFIGS; do
    BOARD_NAME=$(basename "$conf" | sed 's/_config$//')
    echo "============================================================"
    echo "Building for Board: $BOARD_NAME"
    echo "Config: $conf"
    echo "============================================================"

    # Prepare build
    echo "Cleaning..."
    make clean > /dev/null

    echo "Applying configuration..."
    cp "$conf" .config
    make oldconfig > /dev/null

    echo "Compiling..."
    # Capture build start time
    start_time=$(date +%s)
    
    if make -j$(nproc); then
        end_time=$(date +%s)
        duration=$((end_time - start_time))
        echo "Build success in ${duration}s"

        # Organize artifacts
        BOARD_RELEASE_DIR="$RELEASE_DIR/$BOARD_NAME"
        mkdir -p "$BOARD_RELEASE_DIR"
        
        if [ -f "build/OrayOS-Tiny.bin" ]; then
            cp "build/OrayOS-Tiny.bin" "$BOARD_RELEASE_DIR/${BOARD_NAME}.bin"
            echo "Saved: $BOARD_RELEASE_DIR/${BOARD_NAME}.bin"
        fi
        
        if [ -f "build/OrayOS-Tiny.hex" ]; then
            cp "build/OrayOS-Tiny.hex" "$BOARD_RELEASE_DIR/${BOARD_NAME}.hex"
            echo "Saved: $BOARD_RELEASE_DIR/${BOARD_NAME}.hex"
        fi

        if [ -f "build/OrayOS-Tiny.elf" ]; then
            cp "build/OrayOS-Tiny.elf" "$BOARD_RELEASE_DIR/${BOARD_NAME}.elf"
            echo "Saved: $BOARD_RELEASE_DIR/${BOARD_NAME}.elf"
        fi

        # Also copy the config used
        cp .config "$BOARD_RELEASE_DIR/${BOARD_NAME}.config"
    else
        echo "Build FAILED for $BOARD_NAME"
        # Continue to next board? Or exit? User asked to build for all.
        # usually better to continue and report errors for others.
        # But set -e is on. Let's turn it off for the make command or handle it.
        # Actually proper set -e usage:
    fi
done

echo "============================================================"
echo "Build process completed."
echo "Artifacts are in $RELEASE_DIR/"
