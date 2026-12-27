#ifndef DISK_H
#define DISK_H

// Typy partycji MBR
#define PART_EMPTY      0x00
#define PART_FAT16      0x06
#define PART_NTFS       0x07
#define PART_FAT32_CHS  0x0B
#define PART_FAT32_LBA  0x0C
#define PART_LINUX      0x83

// Tryby zamontowanego systemu plików
#define FS_UNKNOWN      0
#define FS_FAT32_RW     1   // Pełny odczyt i zapis
#define FS_NTFS_RO      2   // Tylko do odczytu (Windows XP)
#define FS_EXT_RO       3   // Tylko do odczytu (Linux)
#define FS_FAT16_RO     4   // Tylko do odczytu

typedef struct {
    unsigned char bootable;
    unsigned char chs_start[3];
    unsigned char type;
    unsigned char chs_end[3];
    unsigned int  lba_start;
    unsigned int  sector_count;
} __attribute__((packed)) MbrPartition;

typedef struct {
    int mounted;
    int part_index;
    int fs_type;
    int read_only;
    unsigned int part_lba;
    unsigned int part_sectors;
    unsigned int bytes_per_sec;
    unsigned int sec_per_clus;
    unsigned int reserved_secs;
    unsigned int num_fats;
    unsigned int fat_size_secs;
    unsigned int root_cluster;
    unsigned int current_dir_cluster; // Bieżący katalog (dla dir / cd / mkdir / fopen)
    unsigned int fat_lba;
    unsigned int data_lba;
    char volume_label[12];
    char current_path[64];
} MountedVolume;

// Globalny wolumin dostępny dla terminala, Notatnika i LASM
extern MountedVolume global_vol;

// Sterownik IDE / ATA (PIO LBA28)
int  ata_init(void);
unsigned int ata_get_total_sectors(void);
int  ata_read_sector(unsigned int lba, unsigned char* buffer);
int  ata_write_sector(unsigned int lba, const unsigned char* buffer);

// Partycje MBR, weryfikacja wolnego miejsca i dzielenie partycji
int  mbr_read_partitions(MbrPartition parts[4]);
int  mbr_write_partitions(const MbrPartition parts[4]);
const char* mbr_type_name(unsigned char type);
int  disk_verify_and_wipe_range(unsigned int start_lba, unsigned int sector_count);
int  disk_split_partition(int part_idx, unsigned int first_part_mb, int format_second_fat32, const char* new_label);

// Formatowanie FAT32 i montowanie systemów plików
int  fat32_format_partition(int part_idx, const char* label);
int  fs_mount_partition(int part_idx, MountedVolume* vol);

// Katalogi i pliki w bieżącym katalogu (dir, cd, mkdir, read, write)
int  fs_list_current_dir(MountedVolume* vol, char out_names[32][16], unsigned int out_sizes[32], unsigned char out_is_dir[32]);
int  fat32_mkdir(MountedVolume* vol, const char* dirname_83);
int  fat32_cd(MountedVolume* vol, const char* dirname_83);
int  fat32_read_file(MountedVolume* vol, const char* filename_83, unsigned char* out_buf, unsigned int max_len, unsigned int* out_size);
int  fat32_write_file(MountedVolume* vol, const char* filename_83, const unsigned char* data, unsigned int size);

// Interaktywne menu wyboru/zapisu pliku na dysku (używane przez Notepad i LASM!)
int  fs_file_dialog(int save_mode, const char* title, char out_filename[16]);

// Interaktywny menedżer dysków i partycji
void disk_manager_ui(void);

// Skaner PCI dla kontrolerów SATA / AHCI / IDE
typedef struct {
    int found;
    unsigned char bus, slot, func;
    unsigned short vendor_id, device_id;
    unsigned char prog_if; // 0x01 = AHCI 1.0, inne = SATA Legacy/RAID
    unsigned int abar;     // Adres bazowy rejestrów AHCI (BAR5)
} SataControllerInfo;

int  pci_scan_sata(SataControllerInfo* info);
// Bezpieczny zapis wewnątrz istniejącego pliku/obszaru na partycji innego systemu (np. NTFS/EXT)
int  foreign_fs_write_in_place(MountedVolume* vol, const char* search_tag, const unsigned char* new_data, unsigned int len);



int auto_mount_or_create_fat32(MountedVolume* vol);
#endif
