1. Pre-Flight Check
Before interacting with the device, the script verifies that the compiled binary (native_poc) exists in the local directory. If you forgot to compile it, the script will abort immediately to save time.

2. Device Polling
The script runs an infinite loop that monitors the ADB Daemon. It filters out the unauthorized state (when the device is connected but waiting for screen confirmation). It will pause and wait until the S20 is fully authorized. The sleep 1 command prevents CPU spiking (עומס על המעבד) during this wait.

3. File Deployment
It pushes the binary to /data/local/tmp. This is the standard temporary workspace in Android that allows execution (הרצת קבצים) from the shell without Root permissions. Right after, it modifies the permissions (chmod +x) so the OS allows the file to run.

4. Forensic Logging
This is critical for your Binder and SurfaceFlinger research:

Clear Buffer: adb logcat -c deletes all old log history. This guarantees a Clean Slate (דף חלק).

Real-Time Filter: The script opens a background listener (using &) that only shows messages related to your attack surface: binder, surfaceflinger, and SELinux avc: denied events. It saves the Process ID (LOGCAT_PID) to manage it later.

5. Execution
The script executes your Native C PoC on the S20. The output will be printed directly to your terminal screen.

6. Graceful Cleanup
After execution, it waits for one second. This gives the S20 Kernel time to write the SELinux blocks to the log (because there is a micro-second delay in I/O operations). Finally, it sends a kill command to the background log listener and returns a clean terminal for your next compile.
