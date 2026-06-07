# The Permission Paradox: Deconstructing Android's Graphical Enforcement Chain via Native Binder IPC

## Research Overview
This repository contains an empirical platform security research project aimed at mapping the modern multi-layered enforcement chain of the Android OS. Building upon previous findings from **Android Bootstrap Hijacking** (where advanced banking trojans like *Anatsa* execute code in early application bootstrap phases such as `attachBaseContext`), this research explores a fundamental architectural question: 

*Is it possible to allocate and render a privileged graphical surface during the early bootstrap phase before the high-level Android Framework grants formal authorization?*

Through this project, we demonstrate a logical bypass of the Java-level framework boundaries by shifting to low-level native code (C/C++), interacting directly with the kernel binder driver (`/dev/binder`), and targeting the `SurfaceFlinger` daemon. While the logical validation of the framework is bypassed, the research maps how the final enforcement occurs deep within the kernel space via **SELinux mandatory access controls**.

---

## Architectural Breakdown & Core Mechanics

### 1. The Framework Barrier (Java API)
In a standard execution flow, an application requesting a privileged overlay (using `SYSTEM_ALERT_WINDOW`) calls `WindowManager.addView()`. The high-level AIDL wrapper serializes the payload into a `Parcel` and sends an IPC transaction to the `WindowManagerService` (WMS) inside `system_server`. 
During the early bootstrap phase, the required lifecycle structures and **Window Tokens** are not yet allocated. Any attempt to request a surface results in an immediate logical validation failure:
`android.view.WindowManager$BadTokenException: Unable to add window -- token null is not valid`

### 2. Bypassing WMS via Native Binder Serialization
To bypass the WMS logical token check, we bypass the Java Framework entirely. By dropped down to native C code, we interact directly with the kernel using low-level primitives:
* **`mmap()`:** Establishes a shared memory region (1MB buffer) with the binder driver, enabling high-performance **Single-Copy** memory architecture for incoming data.
* **`ioctl()`:** Acts as a synchronization trigger. Because user-space memory is mapped as read-only, `ioctl()` with `BINDER_WRITE_READ` is required to notify the kernel, enforce thread scheduling, and atomically dispatch the transaction payload to the destination queue.

Instead of heavy pixel rendering over the binder channel (which would saturate the kernel), the architecture relies on a **`BufferQueue`** system. The application allocates an asynchronous graphic buffer via `Gralloc` and transfers only the metadata descriptor within an engineered `ASurfaceTransaction` structure directly to `SurfaceFlinger` (`android.gui.ISurfaceComposer`).

---

## Repository Structure

```text
.
├── README.md                  # This high-signal technical documentation
├── run_poc.sh                 # Automated device watch, deployment, and logging pipeline
├── src                        # Production source code
│   └── native_poc.c           # Native C PoC implementing raw Binder serialization
├── experiments                # Iterative research prototypes and milestones
│   ├── 1_empty_binder_no_mmap.c
│   ├── 2_binder_with_mmap.c
│   ├── 3_empty_parcel.c
│   └── native_surface_flinger_poc.c
└── docs                       # Research assets and references
    ├── assets/                # Logcat crash captures and flow execution diagrams
    └── references/            # Industry whitepapers and core reading list

```

---

## Technical Proof of Concept (PoC) Implementation

The core source code (`src/native_poc.c`) implements a dynamic serialization helper that mimics `parcel.writeInterfaceToken()`. It automatically translates standard ASCII strings into **aligned UTF-16** descriptors directly inside the raw memory buffer, ensuring alignment with AOSP specification checks (`enforceInterface`):

```c
// Dynamic UTF-16 Serialization with strict 4-byte padding control
int write_interface_token(uint32_t *parcel, int start_idx, const char *interface_name) {
    int idx = start_idx;
    size_t len = strlen(interface_name);
    parcel[idx++] = (uint32_t)len; // Length prefix

    uint16_t *utf16_ptr = (uint16_t *)&parcel[idx];
    for (size_t i = 0; i < len; i++) {
        utf16_ptr[i] = (uint16_t)interface_name[i];
    }

    int words_used = ((len * 2) + 3) / 4;
    idx += words_used;
    // ... handles exact memory padding boundary sanitization
    return idx;
}

```

---

## Automated Deployment Pipeline (`run_poc.sh`)

To facilitate rapid testing cycles on target research hardware (e.g., Samsung Galaxy S20), the project features an automated bash deployment harness.

The script operates as a **Passive Observer** on the ADB daemon, automatically detecting authorized USB attachments, handling workspace preparation, wiping logcat buffers, and setting up asynchronous forensic log filtering:

```bash
# Execute the automated environment watcher and runtime harness
./run_poc.sh

```

### The Final Gatekeeper: Kernel-Level SELinux

Once the native PoC bypasses the WMS framework, the raw transaction reaches `SurfaceFlinger`. At this boundary, the experiment captures the platform's ultimate defensive layer. The Android kernel intercepts the transaction (`binder_transaction`), actively injects the immutable process identity (`t->sender_euid`), and validates it against static security policies.

Because the app is sandboxed, the kernel triggers an immediate **SELinux AVC Denial**, proving that security boundaries are strictly maintained at the hardware/kernel intersection rather than relying on logical user-space validation:

```text
type=1400 audit(...): avc: denied { call } for pid=1234 scontext=u:r:untrusted_app:s0 tcontext=u:r:surfaceflinger:s0 tclass=binder

```

---

## Future Research & Blind Spots

This empirical mapping lays the foundation for advanced vulnerability hunting across three primary blind spots:

1. **The Bootstrap Race Condition:** Investigating the micro-second scheduling window during `Zygote.fork()` before `SpecializeCommon` completely locks down and transitions the process domain context to `untrusted_app`.
2. **Memory Corruption in SurfaceFlinger:** Utilizing malformed serialization arrays (e.g., manipulating `acquire_fence_fd` descriptors) to fuzz the native C++ parsing logic of `SurfaceFlinger` for Use-After-Free (UAF) flaws.
3. **Privileged App Abuse (Confused Deputy):** Locating exposed OEM custom Binder interfaces inside privileged system layers (`/system/priv-app`) that hold authorized SELinux context rules to proxy unauthorized rendering commands.
