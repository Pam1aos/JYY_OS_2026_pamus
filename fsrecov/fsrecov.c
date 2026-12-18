#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include "fat32.h"


#define FILE_LEN 2048

typedef struct {
	char name[256];
	u32 first_cluster;
	u32 size;
}__attribute__((packed))DIRFILE;

typedef struct {
	u32 cluster;
	u32 bfsize;
	u32 off_bits;
	u32 width;
	u32 height;
	u16 bitcnt;
	u32 biComp;
	u32 size0image;
}__attribute__((packed))BMPFile;

static BMPFile bmpFile[FILE_LEN];
static int bmpfile_cnt=0;
static DIRFILE dirfile[FILE_LEN];
static int dirfile_cnt=0;

void *map_disk(const char *fname);

/*
void parse_dent(struct fat32dent *dent){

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

//	if (strcmp(dent->DIR_Name == "DCIM"))
	if()


	return;
}
*/
enum page_type_enum{empty_page,bmp_head_page,dir_page,data_page};
static int dir_attr[7]={0x01,0x02,0x04,0x08,0x10,0x20,0x0f};

int is_zero_page(u8*page){
	for (int i = 0; i < 4096; ++i) {
		if (page[i]==0x00){
			return 1;
		}
	}
	return 0;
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
		
		u8 attr =block->DIR_Attr;
		if(attr==0x0F){
			valid++;
			continue;
		}
		if(attr&0xC0){
			continue;
		}
		
		int flag=1;
		for (int j = 0; j < 11; ++j) {
			if(block->DIR_Name[j]<0x20 ||block->DIR_FstClusHI>0x7E){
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

//int calcu_cluster_offset(*page)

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


void parse_BMP(u8 *page,u32 page_offset){
//	for (int i = 0; i < ; ++i) {
//
//	}
	if (page[0] != 0x42 || page[1] != 0x4D) return;

	u32 tmp_cluster=page_offset;

	u32 tmp_bfsize;
	memcpy(&tmp_bfsize,&page[2],(char)4);

	u32 tmp_offbits;
	memcpy(&tmp_offbits,&page[10],(char)4);

	u32 tmp_width;
	memcpy(&tmp_width,&page[18],(char)4);

	u32 tmp_height;
	memcpy(&tmp_height,&page[22],(char)4);

	u16 tmp_bitcnt;
	memcpy(&tmp_bitcnt,&page[28],(char)2);

	u32 tmp_biComp;
	memcpy(&tmp_biComp,&page[30],(char)4);

	u32 tmp_size0image;
	memcpy(&tmp_size0image,&page[34],(char)4);

	if (tmp_bitcnt!=24)return;
	if (tmp_biComp!=0)return;
	if (tmp_width==0||tmp_height==0)return;
	if (tmp_offbits<54 ||tmp_offbits>tmp_bfsize)return;
	if (tmp_bfsize<54)return;


	bmpFile[bmpfile_cnt].cluster=tmp_cluster;
	bmpFile[bmpfile_cnt].bfsize=tmp_bfsize;
	bmpFile[bmpfile_cnt].off_bits=tmp_offbits;
	bmpFile[bmpfile_cnt].width=tmp_width;
	bmpFile[bmpfile_cnt].height=tmp_height;
	bmpFile[bmpfile_cnt].bitcnt=tmp_bitcnt;
	bmpFile[bmpfile_cnt].biComp=tmp_biComp;
	bmpFile[bmpfile_cnt].size0image=tmp_size0image;
	bmpfile_cnt++;

//	u16 tmp_bpp;
//	memcpy(&tmp_bpp,page[22],(char)4);
//	cur_bmpFile->cluster=page[];
//	cur_bmpFile->width;
//	cur_bmpFile->height;
//	cur_bmpFile->bpp;//u16
//	cur_bmpFile->off_bits;
//	cur_bmpFile->bmp_size;
}
/*
 *
 * 偏移  0    1              11  12  13  14            26  28        32
      ┌────┬──────────────┬───┬───┬────┬──────────────┬───┬──────────┐
      │seq │ name1[5]     │0F │typ│cksum│ name2[6]    │0  │ name3[2] │
      │    │ (UTF-16LE)   │   │   │    │ (UTF-16LE)   │   │(UTF-16LE)│
      └────┴──────────────┴───┴───┴────┴──────────────┴───┴──────────┘
 *
 * 偏移	大小	字段	含义
0	11	DIR_Name	8.3 短名，空格填充；0xE5=已删除；0x00=目录结束
11	1	DIR_Attr	属性：0x01 只读、0x02 隐藏、0x04 系统、0x08 卷标、0x10 目录、0x20 归档、0x0F 长文件名
12	1	DIR_NTRes	位 0x08=基本名小写，位 0x10=扩展名小写
13	1	DIR_CrtTimeTenth	创建时间（0.1 秒）
14	2	DIR_CrtTime	创建时间
16	2	DIR_CrtDate	创建日期
18	2	DIR_LastAccDate	最后访问日期
20	2	DIR_FstClusHI	首簇号高 16 位
22	2	DIR_WrtTime	修改时间
24	2	DIR_WrtDate	修改日期
26	2	DIR_FstClusLO	首簇号低 16 位
28	4	DIR_FileSize	文件大小（字节）

	char name[256];
	u32 first_cluster;
	u32 size;

 */

/*
void fun(u32 *cur_block,u32 i,char *tmp_name){

	int check_sum = cur_block[13];

	if(cur_block[11]==0x20){
		struct fat32dent*cur_dent = cur_block;
		u32 tmp_size=cur_dent->DIR_FileSize;
		u32 tmp_first_cluster;
		u32 cluster_LO =cur_dent->DIR_FstClusLO;
		u32 cluster_HI =cur_dent->DIR_FstClusHI;
		tmp_first_cluster = cluster_LO |(cluster_HI<<16);

		dirfile[dirfile_cnt].size=tmp_size;
		dirfile[dirfile_cnt].first_cluster=tmp_first_cluster;
		for (int j = 0; j < 12; ++j) {
			if (j==8) sprintf(dirfile[dirfile_cnt].name,"%c",'.');
			sprintf(dirfile[dirfile_cnt].name,"%c",cur_dent->DIR_Name[i]);
		}
		sprintf();
		dirfile_cnt++;
		i++;
		return;
	}

	if(cur_block[11]==0x0F){
		for (int j = 0; j < 14; ++j) {
			if(cur_block[j]!=0x00){
				if (j<5) sprintf(tmp_name,"%c",cur_block[j+1]);
				if (j>=5 &&j<11) sprintf(tmp_name,"%c",cur_block[j+14]);
				if (j>=11)sprintf( tmp_name,"%c",cur_block[j+28]);
			}else{
				break;
			}
		}
		i++;
		fun(page,cur_block+32*i,&i,tmp_name);
	}


}
*/

void parse_DCIMDir(u8*page){
	for (int i = 0; i < 128; ) {
		u32* cur_block =page+32*i;

		if (cur_block[0]=='.'||(cur_block[0]=='.'&&cur_block[1]=='.'))
			continue;

		if(cur_block[11]==0x20){
			struct fat32dent*cur_dent = cur_block;
			u32 tmp_size=cur_dent->DIR_FileSize;
			u32 tmp_first_cluster;
			u32 cluster_LO =cur_dent->DIR_FstClusLO;
			u32 cluster_HI =cur_dent->DIR_FstClusHI;
			tmp_first_cluster = cluster_LO |(cluster_HI<<16);

			dirfile[dirfile_cnt].size=tmp_size;
			dirfile[dirfile_cnt].first_cluster=tmp_first_cluster;
			for (int j = 0; j < 12; ++j) {
				sprintf(dirfile[dirfile_cnt].name+i,"%c",cur_dent->DIR_Name[i]);
			}
			sprintf();
			dirfile_cnt++;
			return;
		}
//
//		char tmp_name[256]={0};
//		fun(cur_block,&i,tmp_name);
	}
}
//
//void parse_DATA(u8*page){
//
//}


int page_type(u8* page){
	if(is_zero_page(page)){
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

void parse_page(int page_type,u8* page,u32 i){
	switch (page_type) {
		case empty_page:break;
		case bmp_head_page:
			parse_BMP(page,i);
			break;
		case dir_page:
			parse_DCIMDir(page);
			break;
		case data_page:
//			parse_DATA(page);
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

		parse_page(page_type,cur_page,i+2);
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
