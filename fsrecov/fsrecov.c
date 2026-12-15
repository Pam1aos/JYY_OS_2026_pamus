#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include "fat32.h"

void *map_disk(const char *fname);


void parese_dir(struct fat32dent *dir_start)
		/*
	u8  DIR_Name[11] = dir_start->DIR_Name;
	u8  DIR_Attr = dir_start->DIR_Attr;
	u8  DIR_NTRes = dir_start->DIR_NTRes;
	u8  DIR_CrtTimeTenth = dir_start->DIR_CrtTimeTenth;
	u16 DIR_CrtTime =dir_start->DIR_CrtTime;
	u16 DIR_CrtDate = dir_start->DIR_CrtDate;
	u16 DIR_LastAccDate = dir_start->DIR_LastAccDate;
	u16 DIR_FstClusHI =dir_start->DIR_FstClusHI;
	u16 DIR_WrtTime = dir_start->DIR_WrtTime;
	u16 DIR_WrtDate = dir_start->DIR_WrtDate;
	u16 DIR_FstClusLO = dir_start->DIR_FstClusLO;
	u32 DIR_FileSize = dir_start->DIR_FileSize;
	 */

	if (strcmp(dir_start->DIR_Name == "DCIM"))

	return;
}

void frevoc(struct fat32hdr*hdr){
	u32 FAT1_start = hdr->BPB_RsvdSecCnt * hdr->BPB_BytsPerSec;
	u32 FAT2_start = FAT1_start + hdr->BPB_FATSz32*hdr->BPB_BytsPerSec;
	u32 data_sect_start = (hdr->BPB_RsvdSecCnt +hdr->BPB_FATSz32 *2)*hdr->BPB_BytsPerSec;

	u32 root_cluster = hdr->BPB_RootClus;
	u32 root_offset = data_sect_start + (root_cluster -2)*4096;

	u32 len = (hdr->BPB_TotSec32 -hdr->BPB_FATSz32*2-32)* hdr->BPB_BytsPerSec;
	for (int i = 0; i < len; i+=4096) {
		for (int j = 0; j < 128; ++j) {
			parese_dir((struct fat32dent*)(root_offset+i+j*32));
		}
	}



}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s fs-image\n", argv[0]);
        exit(1);
    }

    setbuf(stdout, NULL);

    assert(sizeof(struct fat32hdr) == 512); // defensive

    // map disk image to memory
    struct fat32hdr *hdr = map_disk(argv[1]);


    // TODO: frecov
	frecov(hdr);


    // file system traversal
    munmap(hdr, hdr->BPB_TotSec32 * hdr->BPB_BytsPerSec);
}

void *map_disk(const char *fname) {
    int fd = open(fname, O_RDONLY);

    if (fd < 0) {
        perror(fname);
        goto release;
    }

    off_t size = lseek(fd, 0, SEEK_END);
    if (size == -1) {
        perror(fname);
        goto release;
    }

    struct fat32hdr *hdr = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (hdr == (void *)-1) {
        goto release;
    }

    if (hdr->Signature_word != 0xaa55 ||
            hdr->BPB_TotSec32 * hdr->BPB_BytsPerSec != size) {
        fprintf(stderr, "%s: Not a FAT file image\n", fname);
        munmap(hdr, size);
        goto release;
    }
    close(fd);
    return hdr;

release:
    if (fd >= 0) {
        close(fd);
    }
    exit(1);
}
