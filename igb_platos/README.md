# igb_platos: DebugFS control for Intel igb/i350 NIC

This out-of-tree kernel module exposes a debugfs control file per target Intel igb/i350 NIC to:
- read basic NIC info
- toggle a "user mode" where the interface is administratively down (for user-space datapath experiments)
- mmap the PCI BAR0 (MMIO register window) into userspace for read/write testing
- skeleton ioctl for delivering ring parameters (not wiring hardware rings for safety)

A companion user-space sample shows how to open the control file, mmap BAR0, and issue ioctls.

Note: This module does not replace the `igb` driver. It attaches alongside, referencing the existing net_device by name. It does not program DMA rings to avoid unsafe behavior. If you need full user-space datapath, prefer VFIO/DPDK.

## Layout
- `platos_igb_uapi.h`: shared UAPI for ioctl structures and commands
- `igb_platos.c`: kernel module implementing debugfs + mmap + ioctl
- `Makefile`: kernel module build file
- `user/platos_igb_user.c`: user-space test
- `user/Makefile`: user-space build

## Build
### Prerequisites
- Linux kernel headers for the running kernel (`/lib/modules/$(uname -r)/build`)
- Root privileges to load modules and access debugfs

### Kernel module
```bash
cd /workspace/igb_platos
make
sudo insmod igb_platos.ko ifname=eth0
```
Replace `eth0` with your i350 interface name (e.g., `enp3s0f0`).

Check dmesg for logs.

### User program
```bash
cd /workspace/igb_platos/user
make
```

## Run
Ensure debugfs is mounted:
```bash
sudo mount -t debugfs debugfs /sys/kernel/debug || true
```

Locate the control file (directory named by interface):
```bash
ls -l /sys/kernel/debug/platos_nb/<ifname>/platos
```

Run the user tool:
```bash
sudo ./platos_igb_user /sys/kernel/debug/platos_nb/<ifname>/platos
```

The tool will:
- GET_INFO via ioctl and print queue/cap info
- GET_MODE, then SET_MODE to user mode (down the link), then back to kernel mode
- mmap BAR0 at offset 0 and read a few registers (STATUS/TCTL/RCTL)

## Parameters
- `ifname=<name>`: required module parameter specifying the network interface to attach to
- `disable_on_close=1`: when set (via ioctl COMM), the link will be administratively down when the file is released

## Unload
```bash
sudo rmmod igb_platos
```

## Notes
- mmap uses non-cached mappings and validates range within BAR0. Offset passed to mmap is page-based (vm_pgoff), not a raw physical address.
- SET_MODE uses `dev_close()`/`dev_open()` under `rtnl_lock()` to down/up the interface. No `igb` internal symbols are required.
- COMM ioctl is a placeholder: parameters are accepted and stored, but no DMA mapping or ring programming is performed for safety.
- Tested on x86_64 with Intel i350; other `igb` devices should be similar as long as BAR0 is MMIO.