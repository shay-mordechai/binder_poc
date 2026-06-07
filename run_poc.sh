#!/bin/bash

# Define ANSI color codes for professional terminal output formatting
GREEN='\033[0;32m'
YELLOW='\033[0;33m'
RED='\033[0;31m'
NC='\033[0m' # No Color

BINARY_NAME="native_poc"
TARGET_PATH="/data/local/tmp/$BINARY_NAME"

echo -e "${YELLOW}[*] Starting Android Device Watcher for $BINARY_NAME...${NC}"

# Verify that the native binary exists in the current directory before starting
if [ ! -f "$BINARY_NAME" ]; then
    echo -e "${RED}[-] Error: Local binary '$BINARY_NAME' not found in this directory!${NC}"
    echo -e "${YELLOW}[*] Please compile it first using NDK Clang.${NC}"
    exit 1
fi

echo -e "${YELLOW}[*] Waiting for any Android device to be connected via USB...${NC}"

# Infinite polling loop: Passive Observer on the ADB Daemon
while true; do
    # Check if an authorized device is currently connected
    # We filter out 'unauthorized' states (device connected but awaiting RSA fingerprint confirmation)
    DEVICE_STATUS=$(adb devices | grep -v "List of devices" | grep "device$" | wc -l)

    if [ "$DEVICE_STATUS" -gt 0 ]; then
        echo -e "${GREEN}[+] Android Device Detected and Authorized!${NC}"
        break
    fi

    # 1-second sleep interval to prevent CPU spiking (Polling Control)
    sleep 1
done

echo -e "${YELLOW}[*] Preparing execution pipeline...${NC}"

# 1. Deploy the binary to the target device workspace
echo -e "${YELLOW}[*] Pushing binary to device: $TARGET_PATH...${NC}"
adb push "$BINARY_NAME" "$TARGET_PATH"
if [ $? -ne 0 ]; then
    echo -e "${RED}[-] Failed to push binary to device.${NC}"
    exit 1
fi

# 2. Grant execution permissions (chmod +x)
echo -e "${YELLOW}[*] Granting execution permissions (chmod +x)...${NC}"
adb shell chmod +x "$TARGET_PATH"

# 3. Prepare forensic logging architecture
echo -e "${YELLOW}[*] Clearing old logcat buffers...${NC}"
adb logcat -c # Clear legacy logcat buffers to ensure a clean state

echo -e "${YELLOW}[*] Activating live log filter for SELinux / Kernel...${NC}"
# Execute background logcat listener with real-time filtering for SELinux and Kernel events
adb logcat | grep -E -i "avc:|denied|surfaceflinger|binder" &
LOGCAT_PID=$! # Capture the background listener's Process ID (PID) for graceful termination later

# Brief delay to ensure the kernel listener is fully initialized
sleep 0.5

# 4. Execute the Native PoC on the target device
echo -e "${GREEN}[+] Executing Native PoC on Device:${NC}"
echo -e "------------------------------------------------"
adb shell "$TARGET_PATH"
echo -e "------------------------------------------------"

# Delay to allow asynchronous SELinux AVC denials to flush to the log buffer
sleep 1

# 5. Graceful cleanup and process termination
echo -e "${YELLOW}[*] Stopping live log filter...${NC}"
kill $LOGCAT_PID 2>/dev/null # Terminate the background logcat listener

echo -e "${GREEN}[+] Execution finished successfully.${NC}"
