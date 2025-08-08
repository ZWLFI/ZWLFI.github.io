#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

#include "../platos_igb_uapi.h"

static inline uint32_t mmio_read32(volatile void *base, off_t off)
{
	volatile uint32_t *p = (volatile uint32_t *)((volatile uint8_t *)base + off);
	__sync_synchronize();
	return *p;
}

int main(int argc, char **argv)
{
	const char *ctrl_path;
	int fd;
	struct platos_nic_info_st info;
	int mode;
	void *mmio;
	size_t map_len = 0x10000; /* 64KB */

	if (argc != 2) {
		fprintf(stderr, "usage: %s /sys/kernel/debug/platos_nb/<if>/platos\n", argv[0]);
		return 1;
	}
	ctrl_path = argv[1];

	fd = open(ctrl_path, O_RDWR);
	if (fd < 0) {
		perror("open ctrl");
		return 1;
	}

	if (ioctl(fd, PLATOS_NIC_IOC_GET_INFO, &info) != 0) {
		perror("GET_INFO");
	} else {
		printf("info: caps=0x%x hw_dma_cap=%u dev_type=%u\n", info.caps, info.hw_dma_cap, info.dev_type);
	}

	if (ioctl(fd, PLATOS_NIC_IOC_GET_MODE, &mode) != 0) {
		perror("GET_MODE");
		mode = -1;
	}
	printf("current mode: %d\n", mode);

	mode = 1;
	if (ioctl(fd, PLATOS_NIC_IOC_SET_MODE, &mode) != 0) {
		perror("SET_MODE user");
	}
	printf("switched to user mode (interface down)\n");

	mmio = mmap(NULL, map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (mmio == MAP_FAILED) {
		perror("mmap BAR0");
	} else {
		/* Common registers for e1000/e1000e family */
		#define E1000_STATUS 0x0008
		#define E1000_TCTL   0x0400
		#define E1000_RCTL   0x0100
		uint32_t status = mmio_read32(mmio, E1000_STATUS);
		uint32_t tctl = mmio_read32(mmio, E1000_TCTL);
		uint32_t rctl = mmio_read32(mmio, E1000_RCTL);
		printf("STATUS=0x%08x TCTL=0x%08x RCTL=0x%08x\n", status, tctl, rctl);
		munmap(mmio, map_len);
	}

	mode = 0;
	if (ioctl(fd, PLATOS_NIC_IOC_SET_MODE, &mode) != 0) {
		perror("SET_MODE kernel");
	}
	printf("switched back to kernel mode (interface up)\n");

	close(fd);
	return 0;
}