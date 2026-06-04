# src/filesystem/Makefile - Filesystem support

# FATFS
obj-$(CONFIG_FILESYSTEM_FATFS) += src/filesystem/fatfs/diskio.o \
                                  src/filesystem/fatfs/ff.o \
                                  src/filesystem/fatfs/ffsystem.o \
                                  src/filesystem/fatfs/ffunicode.o

# LittleFS
obj-$(CONFIG_FILESYSTEM_LITTLEFS) += src/filesystem/littlefs/lfs.o \
                                     src/filesystem/littlefs/lfs_util.o \
                                     src/filesystem/littlefs/lfs_port.o

# Includes
INCLUDES += -Isrc/filesystem/fatfs -Isrc/filesystem/littlefs
