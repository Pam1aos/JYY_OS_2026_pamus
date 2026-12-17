#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include "fat32.h"

typedef struct RecovDir{
	char name[256];
	u32 first_cluster;
	u32 size;
}recovdir;

typedef struct BMPFile{
	u32 cluster;
	u32 width;
	u32 height;
	u16 bpp;
	u32 off_bits;
	u32 bmp_size;
}bmpfile;

void *map_disk(const char *fname);


void parse_dent(struct fat32dent *dent){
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
//	if (strcmp(dent->DIR_Name == "DCIM"))
	if()


	return;
}

enum page_type_enum{empty_page,bmp_head_page,dir_page,data_page};
static int dir_attr[7]={0x01,0x02,0x04,0x08,0x10,0x20,0x0f};


int is_zeo_page(u8*page){
	for (int i = 0; i < 4096; ++i) {
		if (page[i]==0x00){
			return 0;
		}
	}
	return 1;
}

int is_dir_page(u8*page){
//	if((page[0]=='.'&&page[11]==0x10)||(page[32]=='.'&&page[33]=='.'&&page[43]==0x10)) {
//		return 1;
//	}
	int valid=0;

	for (int i = 0; i < 128; ++i) {
		const struct fat32dent *block = (struct fat32dent*)(page+i*32);
		if(block->DIR_Name[0]==0x00) break;
		if(block->DIR_Name[0]==0xE5){
			continue;
		}
		
		u8 attr =block[11];
		if(attr==0x0F){
			valid++;
			continue;
		}
		
		if(attr&0xC0){
			continue;
		}
		
		int flag=1;
		for (int j = 0; j < 11; ++j) {
			if(block[j]<0x20 ||block[j]>0x7E){
				flag=0;
				break;
			}
		}
		if (!flag)continue;
		
		if(block[20]!-0)continue;
		valid++;
	}
	
	return valid>=2;
}


/*
int randtest_Dir(u8 *page){
	for (int i = 0; i < 20; ++i) {
		int rand_num = ((rand()+78+i)/11)%4096;
		//0x01 只读、0x02 隐藏、0x04 系统、0x08 卷标、0x10 目录、0x20 归档、0x0F 长文件名
		for (int j = 0; j < 7; ++j) {
			if(page[rand_num]==dir_attr[j]){
				continue;
			}
		}
	}
	return 1;
}


int check_Dir(u8*page,u32 clusetrs){
	for (int i = 0; i < 11; ++i) {
		u8*offset_asc = (page[i]);
		if (offset_asc<0x20 || offset_asc>0x7E){
			return 0;
		}
	}
	u8* offset_FstClusHI = (u8*)(&page[20]);
	u8* offset_FstClusLO = (u8*)(&page[26]);

	if(offset_FstClusHI !=0 || offset_FstClusLO!=0 ){
		if (offset_FstClusHI<2 || offset_FstClusHI>2+clusetrs-1 || offset_FstClusLO<2 || offset_FstClusLO>2+clusetrs-1){
			return -1;
		}
	}

	return 1;
}
*/

/*
6.2 BITMAPFILEHEADER（14 字节）
偏移	大小	字段	本例值	含义
0	2	bfType	42 4D（"BM"）	文件类型魔数
2	4	bfSize	0x000FCF2E	整个文件大小（字节）
6	2	bfReserved1	0	保留
8	2	bfReserved2	0	保留
10	4	bfOffBits	0x36 = 54	像素数据起始偏移
6.3 BITMAPINFOHEADER（40 字节）
偏移	大小	字段	本例值	含义
14	4	biSize	40	本结构大小
18	4	biWidth	514	宽度（像素），有符号
22	4	biHeight	671	高度（像素），有符号；正数=自下而上
26	2	biPlanes	1	平面数，恒为 1
28	2	biBitCount	24	每像素位数（24 = 3 字节）
30	4	biCompression	0	压缩方式，0=不压缩
34	4	biSizeImage	0x000FCEF8	像素数据大小（可为 0）
38	4	biXPelsPerMeter	3780	水平分辨率
42	4	biYPelsPerMeter	3780	垂直分辨率
46	4	biClrUsed	0	调色板颜色数（24-bit 为 0）
50	4	biClrImportant	0	重要颜色数（0=全部）
  */
void parse_BMP(u8 *page){
	
}

void parse_DCIMDir(u8*page){

}

void parse_DATA(u8*page){

}



int page_type(u8* page,u32 clusters){
	if(is_zeo_page(page)){
		return empty_page;
	}

	if(page[0]==0x42 && page[1]==0x4d){
		return bmp_head_page;
	}

//	if((page[0]=='.'&&page[11]==0x10)||(page[32]=='.'&&page[33]=='.'&&page[43]==0x10)){
//		return root_dir_page;
//	}else if(randtest_Dir(page)&&check_Dir(page,clusters)){
//		return dir_page;
//	}
	if(is_dir_page(page)){
		return dir_page;
	}

	return data_page;
}

void parse_page(int page_type,u8*page){
	switch (page_type) {
		case empty_page:break;
		case bmp_head_page:
			parse_BMP(page);
			break;
		case dir_page:
			parse_DCIMDir(page);
			break;
		case data_page:
			parse_DATA(page);
			break;
	}
	return;
}

void frevoc(struct fat32hdr*hdr){
	u32 FAT1_start = hdr->BPB_RsvdSecCnt * hdr->BPB_BytsPerSec;
	u32 FAT2_start = FAT1_start + hdr->BPB_FATSz32*hdr->BPB_BytsPerSec;
	u32 data_sect = (hdr->BPB_RsvdSecCnt +hdr->BPB_FATSz32 *hdr->BPB_NumFATs)*hdr->BPB_BytsPerSec;
	u32 data_sect_start = (u8*)hdr+data_sect;
//
//	u32 root_cluster = hdr->BPB_RootClus;
//	u32 root_dir_offset = data_sect_start + (root_cluster -2)*4096;

	u32 data_sec_size= (hdr->BPB_TotSec32 -hdr->BPB_FATSz32*hdr->BPB_NumFATs-hdr->BPB_RsvdSecCnt)* hdr->BPB_BytsPerSec;
	u32 page_size = (hdr->BPB_BytsPerSec*hdr->BPB_SecPerClus);
	u32 pages = data_sec_size/page_size;
	u32 blocks_per_page = page_size/sizeof (struct fat32dent);
	u32 block_size = sizeof (struct fat32dent);

	for (u32 i= 0; i < pages; i++) {
		u8 * cur_page = data_sect_start+ (u64)i*page_size;

//		if(!is_dir_cluster(cur_page))
//			continue;

		int page_type =  page_type(cur_page);

		parse_page(page_type);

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
