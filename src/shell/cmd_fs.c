#include "shell.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>

static FATFS fs;
static char work_buffer[4096];

int cmd_mount(int argc, char *argv[])
{
	FRESULT res;
	// Mount the default drive (0: or "")
	res = f_mount(&fs, "", 1);
	if (res == FR_OK) {
		printf("Mount successful\r\n");

		// Print usage
		DWORD fre_clust, fre_sect, tot_sect;
		FATFS *pfs;
		res = f_getfree("", &fre_clust, &pfs);
		if (res == FR_OK) {
			tot_sect = (pfs->n_fatent - 2) * pfs->csize;
			fre_sect = fre_clust * pfs->csize;
			printf("Total: %lu KiB, Free: %lu KiB\r\n",
			       tot_sect / 2, fre_sect / 2);
		}
	} else {
		printf("Mount failed: %d\r\n", res);
	}
	return 0;
}

int cmd_ls(int argc, char *argv[])
{
	DIR dir;
	FILINFO fno;
	FRESULT res;
	char *path = "";

	if (argc > 1)
		path = argv[1];

	res = f_opendir(&dir, path);
	if (res == FR_OK) {
		while (1) {
			res = f_readdir(&dir, &fno);
			if (res != FR_OK || fno.fname[0] == 0)
				break;

			if (fno.fattrib & AM_DIR) {
				printf("   <DIR>   %s\r\n", fno.fname);
			} else {
				printf("%10lu %s\r\n", fno.fsize, fno.fname);
			}
		}
		f_closedir(&dir);
	} else {
		printf("ls failed: %d\r\n", res);
	}
	return 0;
}

int cmd_mkdir(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: mkdir <path>\r\n");
		return -1;
	}
	FRESULT res = f_mkdir(argv[1]);
	if (res != FR_OK) {
		printf("mkdir failed: %d\r\n", res);
	}
	return 0;
}

int cmd_cat(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: cat <path>\r\n");
		return -1;
	}

	FIL fil;
	FRESULT res;
	UINT br;

	res = f_open(&fil, argv[1], FA_READ);
	if (res == FR_OK) {
		while (1) {
			res = f_read(&fil, work_buffer, sizeof(work_buffer),
				     &br);
			if (res != FR_OK || br == 0)
				break;
			for (UINT i = 0; i < br; i++)
				putchar(work_buffer[i]);
		}
		f_close(&fil);
		putchar('\n');
	} else {
		printf("open failed: %d\r\n", res);
	}
	return 0;
}

int cmd_rm(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: rm <path>\r\n");
		return -1;
	}
	FRESULT res = f_unlink(argv[1]);
	if (res != FR_OK) {
		printf("rm failed: %d\r\n", res);
	}
	return 0;
}

int cmd_mkfile(int argc, char *argv[])
{
	if (argc < 3) {
		printf("Usage: mkfile <path> <content>\r\n");
		return -1;
	}

	FIL fil;
	FRESULT res;
	UINT bw;

	res = f_open(&fil, argv[1], FA_WRITE | FA_CREATE_ALWAYS);
	if (res == FR_OK) {
		res = f_write(&fil, argv[2], strlen(argv[2]), &bw);
		if (res == FR_OK) {
			printf("Written %u bytes\r\n", bw);
		} else {
			printf("write failed: %d\r\n", res);
		}
		f_close(&fil);
	} else {
		printf("open failed: %d\r\n", res);
	}
	return 0;
}

/* LittleFS Commands */
#ifdef CONFIG_FILESYSTEM_LITTLEFS
#include "lfs.h"

extern lfs_t lfs;
extern const struct lfs_config cfg;
extern void fs_littlefs_init(void); // From lfs_port.c

int cmd_lmount(int argc, char *argv[])
{
	(void)argc;
	(void)argv;
	fs_littlefs_init();
	printf("LittleFS mounted (or re-mounted).\r\n");
	return 0;
}

int cmd_lls(int argc, char *argv[])
{
	lfs_dir_t dir;
	struct lfs_info info;
	const char *path = "/";

	if (argc > 1)
		path = argv[1];

	int err = lfs_dir_open(&lfs, &dir, path);
	if (err) {
		printf("lfs_dir_open failed: %d\r\n", err);
		return 0;
	}

	while (true) {
		int res = lfs_dir_read(&lfs, &dir, &info);
		if (res < 0) {
			printf("lfs_dir_read failed: %d\r\n", res);
			break;
		}
		if (res == 0)
			break;

		if (info.type == LFS_TYPE_DIR) {
			printf("   <DIR>   %s\r\n", info.name);
		} else {
			printf("%10lu %s\r\n", info.size, info.name);
		}
	}

	lfs_dir_close(&lfs, &dir);
	return 0;
}

int cmd_lmkdir(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: lmkdir <path>\r\n");
		return -1;
	}
	int err = lfs_mkdir(&lfs, argv[1]);
	if (err) {
		printf("lfs_mkdir failed: %d\r\n", err);
	}
	return 0;
}

int cmd_lcat(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: lcat <path>\r\n");
		return -1;
	}

	lfs_file_t file;
	int err = lfs_file_open(&lfs, &file, argv[1], LFS_O_RDONLY);
	if (err) {
		printf("lfs_file_open failed: %d\r\n", err);
		return 0;
	}

	// Reuse global buffer from cmd_fs fatfs part, careful about size/concurrency
	// Actually work_buffer is static char work_buffer[4096]; defined at top of file
	// Assuming shell is single threaded task

	// Read in chunks
	while (1) {
		lfs_ssize_t res = lfs_file_read(&lfs, &file, work_buffer,
						sizeof(work_buffer));
		if (res < 0) {
			printf("Error reading file: %ld\r\n", res);
			break;
		}
		if (res == 0)
			break;

		for (lfs_ssize_t i = 0; i < res; i++)
			putchar(work_buffer[i]);
	}

	lfs_file_close(&lfs, &file);
	putchar('\n');
	return 0;
}

int cmd_lrm(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: lrm <path>\r\n");
		return -1;
	}
	int err = lfs_remove(&lfs, argv[1]);
	if (err) {
		printf("lfs_remove failed: %d\r\n", err);
	}
	return 0;
}

int cmd_lmkfile(int argc, char *argv[])
{
	if (argc < 3) {
		printf("Usage: lmkfile <path> <content>\r\n");
		return -1;
	}

	lfs_file_t file;
	int err = lfs_file_open(&lfs, &file, argv[1],
				LFS_O_RDWR | LFS_O_CREAT | LFS_O_TRUNC);
	if (err) {
		printf("lfs_file_open failed: %d\r\n", err);
		return 0;
	}

	lfs_ssize_t res = lfs_file_write(&lfs, &file, argv[2], strlen(argv[2]));
	if (res < 0) {
		printf("Write failed: %ld\r\n", res);
	} else {
		printf("Written %ld bytes\r\n", res);
	}

	lfs_file_close(&lfs, &file);
	return 0;
}

#endif /* CONFIG_FILESYSTEM_LITTLEFS */

/* End of file */

// ==================== 新增内部 Flash LittleFS 命令 ====================
#ifdef CONFIG_FILESYSTEM_LITTLEFS
// 声明内部 Flash 相关的全局变量和初始化函数（来自 lfs_port.c）
extern lfs_t lfs_internal;
extern void fs_littlefs_init_internal(void);

int cmd_ilmount(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    fs_littlefs_init_internal();
    printf("LittleFS on internal flash mounted.\r\n");
    return 0;
}

int cmd_ills(int argc, char *argv[])
{
    lfs_dir_t dir;
    struct lfs_info info;
    const char *path = "/";

    if (argc > 1)
        path = argv[1];

    int err = lfs_dir_open(&lfs_internal, &dir, path);
    if (err) {
        printf("ills: lfs_dir_open failed: %d\r\n", err);
        return 0;
    }

    while (1) {
        int res = lfs_dir_read(&lfs_internal, &dir, &info);
        if (res < 0) {
            printf("ills: lfs_dir_read failed: %d\r\n", res);
            break;
        }
        if (res == 0)
            break;

        if (info.type == LFS_TYPE_DIR) {
            printf("   <DIR>   %s\r\n", info.name);
        } else {
            printf("%10lu %s\r\n", info.size, info.name);
        }
    }

    lfs_dir_close(&lfs_internal, &dir);
    return 0;
}

int cmd_ilmkdir(int argc, char *argv[])
{
    if (argc < 2) {
        printf("Usage: ilmkdir <path>\r\n");
        return -1;
    }
    int err = lfs_mkdir(&lfs_internal, argv[1]);
    if (err) {
        printf("ilmkdir failed: %d\r\n", err);
    }
    return 0;
}

int cmd_ilcat(int argc, char *argv[])
{
    if (argc < 2) {
        printf("Usage: ilcat <path>\r\n");
        return -1;
    }

    lfs_file_t file;
    int err = lfs_file_open(&lfs_internal, &file, argv[1], LFS_O_RDONLY);
    if (err) {
        printf("ilcat: lfs_file_open failed: %d\r\n", err);
        return 0;
    }

    // 复用全局 work_buffer（已在文件开头定义 static char work_buffer[4096];）
    while (1) {
        lfs_ssize_t res = lfs_file_read(&lfs_internal, &file, work_buffer, sizeof(work_buffer));
        if (res < 0) {
            printf("ilcat: error reading file: %ld\r\n", res);
            break;
        }
        if (res == 0)
            break;
        for (lfs_ssize_t i = 0; i < res; i++)
            putchar(work_buffer[i]);
    }

    lfs_file_close(&lfs_internal, &file);
    putchar('\n');
    return 0;
}

int cmd_ilrm(int argc, char *argv[])
{
    if (argc < 2) {
        printf("Usage: ilrm <path>\r\n");
        return -1;
    }
    int err = lfs_remove(&lfs_internal, argv[1]);
    if (err) {
        printf("ilrm failed: %d\r\n", err);
    }
    return 0;
}

int cmd_ilmkfile(int argc, char *argv[])
{
    if (argc < 3) {
        printf("Usage: ilmkfile <path> <content>\r\n");
        return -1;
    }

    lfs_file_t file;
    int err = lfs_file_open(&lfs_internal, &file, argv[1], LFS_O_RDWR | LFS_O_CREAT | LFS_O_TRUNC);
    if (err) {
        printf("ilmkfile: lfs_file_open failed: %d\r\n", err);
        return 0;
    }

    lfs_ssize_t res = lfs_file_write(&lfs_internal, &file, argv[2], strlen(argv[2]));
    if (res < 0) {
        printf("ilmkfile: write failed: %ld\r\n", res);
    } else {
        printf("Written %ld bytes\r\n", res);
    }

    lfs_file_close(&lfs_internal, &file);
    return 0;
}
#endif /* CONFIG_FILESYSTEM_LITTLEFS */
