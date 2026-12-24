# PS Portal 7.3.0 Root — Status Report for Creator
**Date:** 2026-12-24
**Device:** PS Portal FW 7.3.0, Android 13, Qualcomm bengal, kernel 5.15.74

---

## WHERE WE ARE

**ROOT + ADB COMPLETE. The device is jailbroken and accepting ADB connections.**

```
adb connect 192.168.137.218:5555
adb devices → 192.168.137.218:5555 device product:bengal_515
adb shell id → uid=2000(shell) context=kernel
```

The full exploit chain works end-to-end (v267 final):
1. Stage1 → Stage2 jump ✅
2. PTE fix + g_r mprotect patch ✅
3. init_task validate (swapper comm check) ✅
4. Task walk → find our PID ✅
5. Cred patch → uid=0, full caps ✅
6. SELinux → permissive ✅
7. clone() fork ✅ (AB marker)
8. Child alive ✅ (CH marker)
9. execve("/system/bin/sh") ✅ (was EFAULT, fixed with stack strings)
10. Shell commands run as root ✅ (rc_out.txt: uid=0 confirmed)
11. adb_keys installed ✅
12. setcon + setprop service.adb.tcp.port 5555 ✅
13. setcon + setprop ctl.restart adbd ✅
14. **adbd running on TCP:5555, managed by init** ✅

---

## THE JOURNEY TO GET HERE (issues solved, in order)

### Issue 1: Stage2 not executing (s2=1)
**Root cause:** Binary content sensitivity. The gzip+b64 of the compiled shellcode must land at specific sizes for the GPU heap spray to work. Our Windows clang 21.1.0 compiler produces different machine code than the original developer's toolchain — same source → different binary → different gzip bytes → exploit fails.
**Fix:** A second AI assistant with a different compiler handles the native builds. Their toolchain produces working binaries.

### Issue 2: GPU state degradation
**Root cause:** After ~7+ exploit runs without reboot, the GPU/driver state degrades and stage2 stops executing entirely.
**Fix:** Reboot the Portal to clear GPU state. Reliable fix every time.

### Issue 3: Unreliable marker diagnostics (false positives)
**Root cause:** Unanchored `grep -q CH` matched "CACHE", `grep -q OK` matched "INVOKE" in ART output mixed into rb.log.
**Fix:** Anchored greps: `grep -q '^CH$'`, `grep -q '^XE$'`, etc.

### Issue 4: runShellCmd is NOT root
**Root cause:** Stage2 patches only the main thread's task_struct (matches getpid()=TGID). The GPU helper thread that executes system() for runShellCmd has a DIFFERENT task_struct with uid 10059. ALL JS-side shell commands are unprivileged.
**Impact:** Only the native fork child (clone+execve in stage2) runs as root. The JS side can only do things allowed for uid 10059.
**Exception:** `setprop persist.sys.usb.config mtp,adb` works from uid 10059 under permissive SELinux (property_contexts allows it for the app uid).

### Issue 5: Fork child produces no observable effects
**Symptom:** AB marker confirms clone() succeeded, but rc_out.txt never created across ALL versions.
**Root cause:** This was actually Issue 6 (EFAULT) — execve was silently failing.

### Issue 6: execve returns EFAULT (errno 14) ← THE BIG ONE
**Root cause:** The argv string literals (`"/system/bin/sh"`, `"-c"`, the command) lived in `.rodata` inside the injected DEX region. After clone(), the child's copy-on-write address space couldn't properly resolve these .rodata pointers when the kernel's `strncpy_from_user` tried to read them during execve.

**Diagnostic path:**
- First confirmed child runs (CH marker) but execve fails (XE marker)
- Tested errno probes: ENOENT(2)=no, ENOEXEC(8)=no, EACCES(13)=no, EPERM(1)=no
- Widened probes: EFAULT(14)=**YES**

**Fix:** Copy strings to stack `char[]` arrays before execve. Stack memory is always kernel-readable:
```c
// BEFORE (broken — .rodata pointers):
const char*v[]={"/system/bin/sh","-c","command...",0};

// AFTER (working — stack copies):
char path[]="/system/bin/sh";
char flag[]="-c";
char cmd[]="echo -1000>...";
const char*v[]={path,flag,cmd,0};
```

### Issue 7: Child-patch design stalls
**Root cause:** Restructuring so the fork child does its own task walk (the 5.1.0 proven pattern) causes the child to stall — the GPU physical memory reads from the child process are unreliable.
**Verdict:** Parent-patch design is the proven path on 7.3.0. Parent walks+patches+forks, child execves.

### Issue 8: LMK killing spawned processes
**Root cause:** Android's Low Memory Killer sends SIGKILL (exit 137) to processes without OOM protection.
**Fix:** `echo -1000>/proc/self/oom_score_adj` as first command in fork child.

### Issue 9: rc_out.txt unreadable from JS
**Root cause:** The fork child (uid=0) creates rc_out.txt with root ownership. The JS reader (uid 10059) can't open it.
**Fix:** Add `chmod 644 rc_out.txt` to the fork command.

### Issue 10: setprop denied from platform_app context
**Root cause:** `service.adb.tcp.port` and `ctl.*` properties check the caller's SELinux context, not just uid. Even as root under permissive SELinux, `u:r:platform_app` can't write these properties.
**Fix:** setcon transitions before each setprop:
```sh
echo -n u:r:adbd:s0>/proc/self/attr/current;setprop service.adb.tcp.port 5555
echo -n u:r:usbd:s0>/proc/self/attr/current;setprop ctl.restart adbd
```

### Issue 11: ctl.start is a no-op when adbd already "running"
**Root cause:** If `init.svc.adbd=running` from a stale state, `ctl.start adbd` does nothing. Init thinks it's already running.
**Fix:** Use `ctl.restart adbd` instead — forces init to respawn adbd AFTER `service.adb.tcp.port` is set.

### Issue 12: adbd dies after ~1s when directly exec'd
**Root cause:** Direct exec of `/apex/com.android.adbd/bin/adbd` creates an orphan with no TCP port property and no init supervision. It starts, finds nothing to bind to, and exits.
**Fix:** Use `ctl.restart adbd` to let init own and manage adbd with auto-restart.

---

## FINAL STATE (v267 — ADB WORKING)

All issues solved. The fork child command (stack-copied into mbuf[512]):
```sh
echo -1000>/proc/self/oom_score_adj;echo R>rc_out.txt;id>>rc_out.txt;
cp adbkey.pub /data/misc/adb/adb_keys;chmod 644 /data/misc/adb/adb_keys;
echo -n u:r:adbd:s0>/proc/self/attr/current;setprop service.adb.tcp.port 5555;
echo -n u:r:usbd:s0>/proc/self/attr/current;setprop ctl.restart adbd;sleep 1;
pidof adbd>>rc_out.txt;chmod 644 rc_out.txt
```

Verified on-device (Dec 24 ~05:23): `port=0` (prop set), `svc=0` (init running), `rcp=0` (pidof hit), `adb connect` → device.

---

## REMAINING WORK

### Custom launcher install (the original end goal)
Now that ADB works, install the custom launcher APK via:
```sh
adb install launcher.apk
adb shell am start -n com.package.name/.MainActivity
```
The signature bypass (`ro.vendor.disable.forbid_installapk` prop patch) may need to be added to the fork command if `pm install` rejects unsigned APKs.

### hubPowerCtrl does NOT persist across reboot
The USB hub power gate resets on every boot. `persist.sys.usb.config mtp,adb` survives reboot, but `hubPowerCtrl=1` must be re-set. Consider adding it to the fork command.

### Reliability
- uid0 cred-write lands ~1-in-3 runs (physical writeback race)
- s2 landing degrades after ~10 runs → reboot Portal
- Chain is RAM-only — reboot reverts everything, must re-exploit each boot

---

## KEY DIFFERENCES FROM 5.1.0 CHAIN

| Aspect | 5.1.0 (original creator) | 7.3.0 (our port) |
|--------|--------------------------|-------------------|
| Shellcode | Compiled C binary (root_adb_sc.c), full program | Inline asm in DEX method body (myroot.c) |
| Observability | UDP raw socket to host:9999 | ps() to fd 1 + grep on rb.log |
| Cred patch | Fork child patches itself | Parent patches, child inherits |
| adbd start | ctl.start adbd (via init service) | ctl.restart adbd (via init, same approach) ✅ |
| setcon | Yes — adbd + usbd contexts | Yes — same transitions, confirmed required ✅ |
| Cgroup detach | Yes | OOM pin only (works; cgroup detach not yet added) |
| PTE cleanup | Clears forged PTEs before fork | No (PTEs are in KGSL driver, not task mm) |
| DEX size | 44920 bytes | 49460 bytes |
| Kernel symbols | Different offsets | Different offsets (expected) |
| selinux_state offset | +0x2cad8b8 | +0x2cbd8b8 |

---

## KEY CONSTRAINTS

- **Binary content sensitivity:** The EXACT bytes of the compiled shellcode matter for heap spray. Same source → different compiler → different binary → exploit may fail. The second AI's compiler works; our clang 21.1.0 doesn't.
- **s2 size budget:** Keep stage2 small. Heavy diagnostics break heap spray.
- **b64 safe values:** 30484, 30500, 30520, 30536, 30552, 30560 have all worked at some point. Content-dependent.
- **Reboot after ~7 failed runs:** GPU state degrades. Fresh boot required.
- **Portal IP:** 192.168.137.218 (Windows mobile hotspot)
- **Server:** `python pspp_server.py --root .. --gw 192.168.137.1`

---

## FILE LOCATIONS

| What | Where |
|------|-------|
| **Final exploit (v267)** | **`C:\Users\Owner\Desktop\New folder (6)\myroot_v267_final.c`** |
| Live exploit source | `C:\Users\Owner\psportal-root\myroot\myroot.c` |
| JS post-exploit | `C:\Users\Owner\psportal-root\serve_www\root_adb.js` |
| Payload (DEX+key) | `C:\Users\Owner\psportal-root\serve_www\root_adb_payload.js` |
| HTML page | `C:\Users\Owner\psportal-root\serve_www\index.html` |
| Server | `C:\Users\Owner\psportal-root\scripts\pspp_server.py` |
| Access log | `C:\Users\Owner\psportal-root\scripts\access.log` |
| Exfil log | `C:\Users\Owner\psportal-root\scripts\exfil_rb.bin` |
| 5.1.0 reference docs | `C:\Users\Owner\Desktop\ps-portal-shared\` |
| Build/handoff docs | `C:\Users\Owner\Desktop\New folder (6)\` |

---

## TL;DR

**ADB IS WORKING.** The full chain is complete on PS Portal 7.3.0 (v267 final, Dec 24 ~05:23). `adb connect 192.168.137.218:5555` → device. 12 issues solved over the session. The two critical fixes that broke the deadlock: (1) copy execve strings to stack to fix EFAULT in clone child's COW'd mm, and (2) setcon transitions before setprop because property_service checks SELinux context even under permissive. Final code: `C:\Users\Owner\Desktop\New folder (6)\myroot_v267_final.c`. Next: install custom launcher via ADB.
