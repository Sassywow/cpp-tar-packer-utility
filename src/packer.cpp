#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

// POSIX Tar Header structure (512 bytes)
struct TarHeader {
    char name[100];     // File name
    char mode[8];       // File mode (octal)
    char uid[8];        // Owner user ID (octal)
    char gid[8];        // Owner group ID (octal)
    char size[12];      // File size (octal)
    char mtime[12];     // Modification time (octal)
    char chksum[8];     // Header checksum (octal)
    char typeflag;      // Link indicator (Typeflag)
    char linkname[100]; // Linked file name
    char magic[6];      // Magic ("ustar\0")
    char version[2];    // Version ("00")
    char uname[32];     // Owner user name
    char gname[32];     // Owner group name
    char devmajor[8];   // Device major
    char devminor[8];   // Device minor
    char prefix[155];   // Prefix
    char padding[12];   // Padding to make it exactly 512 bytes
};

static_assert(sizeof(TarHeader) == 512, "TarHeader must be exactly 512 bytes");

// Helper to convert size to octal string
std::string to_octal(uint64_t val, int width) {
    std::stringstream ss;
    ss << std::setw(width - 1) << std::setfill('0') << std::oct << val;
    std::string s = ss.str();
    if (s.length() >= static_cast<size_t>(width)) {
        s = s.substr(s.length() - width + 1);
    }
    return s;
}

// Helper to parse octal string to integer
uint64_t parse_octal(const char* ptr, int size) {
    uint64_t val = 0;
    // Skip leading spaces or nulls
    int i = 0;
    while (i < size && (ptr[i] == ' ' || ptr[i] == '\0')) i++;
    
    while (i < size && ptr[i] >= '0' && ptr[i] <= '7') {
        val = val * 8 + (ptr[i] - '0');
        i++;
    }
    return val;
}

// Compute checksum of the header (calculating chksum block filled with spaces)
void calculate_checksum(TarHeader& header) {
    std::memset(header.chksum, ' ', 8);
    
    unsigned int sum = 0;
    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&header);
    for (size_t i = 0; i < 512; ++i) {
        sum += ptr[i];
    }
    
    std::string oct = to_octal(sum, 7); // 6 octal digits + null + space
    std::memcpy(header.chksum, oct.c_str(), 7);
    header.chksum[7] = ' ';
}

// Formats a file into a Tar Header structure
bool create_header(const fs::path& filepath, const std::string& tar_path_name, TarHeader& header) {
    std::memset(&header, 0, sizeof(TarHeader));
    
    // Copy file name (truncate if too long, support prefix if needed, keep simple here)
    std::strncpy(header.name, tar_path_name.c_str(), 99);
    
    // Set file mode and link indicators
    if (fs::is_directory(filepath)) {
        std::strncpy(header.mode, "0000755", 7);
        std::strncpy(header.size, to_octal(0, 11).c_str(), 11);
        header.typeflag = '5'; // Directory typeflag
    } else {
        std::strncpy(header.mode, "0000644", 7);
        uint64_t file_size = fs::file_size(filepath);
        std::strncpy(header.size, to_octal(file_size, 11).c_str(), 11);
        header.typeflag = '0'; // Normal file typeflag
    }
    
    // Default Owner info (UID/GID)
    std::strncpy(header.uid, "0000000", 7);
    std::strncpy(header.gid, "0000000", 7);
    
    // Modification time
    auto write_time = fs::last_write_time(filepath);
    auto time_epoch = std::chrono::duration_cast<std::chrono::seconds>(
        write_time.time_since_epoch()
    ).count();
    std::strncpy(header.mtime, to_octal(time_epoch, 11).c_str(), 11);
    
    // POSIX standards (magic/version)
    std::memcpy(header.magic, "ustar", 5);
    header.version[0] = '0';
    header.version[1] = '0';
    
    calculate_checksum(header);
    return true;
}

// Packs a directory/files into a tar archive
bool pack(const std::string& src_path, const std::string& tar_name) {
    std::ofstream tar_file(tar_name, std::ios::binary);
    if (!tar_file) {
        std::cerr << "Error: Could not create output file: " << tar_name << std::endl;
        return false;
    }
    
    fs::path root(src_path);
    if (!fs::exists(root)) {
        std::cerr << "Error: Source path " << src_path << " does not exist." << std::endl;
        return false;
    }
    
    std::vector<fs::path> paths_to_pack;
    if (fs::is_directory(root)) {
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            paths_to_pack.push_back(entry.path());
        }
    } else {
        paths_to_pack.push_back(root);
    }
    
    char block_padding[512];
    std::memset(block_padding, 0, 512);

    for (const auto& path : paths_to_pack) {
        // Calculate relative name for archive
        std::string rel_name = fs::relative(path, root.parent_path()).lexically_normal().generic_string();
        if (fs::is_directory(path) && rel_name.back() != '/') {
            rel_name += '/'; // Directory names in tar should end in a slash
        }

        std::cout << "Packing: " << rel_name << std::endl;

        TarHeader header;
        if (!create_header(path, rel_name, header)) {
            continue;
        }

        // Write header
        tar_file.write(reinterpret_cast<const char*>(&header), 512);

        // Write content for files
        if (fs::is_regular_file(path)) {
            std::ifstream content_file(path, std::ios::binary);
            if (!content_file) {
                std::cerr << "Warning: Could not read file content: " << path << std::endl;
                continue;
            }

            uint64_t bytes_left = fs::file_size(path);
            char buffer[4096];
            
            while (bytes_left > 0 && content_file) {
                uint64_t to_read = std::min(bytes_left, static_cast<uint64_t>(sizeof(buffer)));
                content_file.read(buffer, to_read);
                tar_file.write(buffer, to_read);
                bytes_left -= to_read;
            }

            // Align to 512-byte block boundaries
            uint64_t remainder = fs::file_size(path) % 512;
            if (remainder > 0) {
                tar_file.write(block_padding, 512 - remainder);
            }
        }
    }

    // Write final 1024 bytes of nulls (two blocks of 512) to terminate archive
    tar_file.write(block_padding, 512);
    tar_file.write(block_padding, 512);

    std::cout << "\nArchive created successfully: " << tar_name << std::endl;
    return true;
}

// Extracts a tar archive
bool unpack(const std::string& tar_name, const std::string& dest_dir) {
    std::ifstream tar_file(tar_name, std::ios::binary);
    if (!tar_file) {
        std::cerr << "Error: Could not open tar archive: " << tar_name << std::endl;
        return false;
    }

    fs::path dest(dest_dir);
    fs::create_directories(dest);

    char buffer[512];
    
    while (tar_file.read(buffer, 512)) {
        // Stop if we hit a null header block
        bool all_zeros = true;
        for (int i = 0; i < 512; i++) {
            if (buffer[i] != 0) {
                all_zeros = false;
                break;
            }
        }
        if (all_zeros) {
            // Check next block
            tar_file.read(buffer, 512);
            break;
        }

        const TarHeader* header = reinterpret_cast<const TarHeader*>(buffer);
        std::string file_name(header->name);
        
        // Safety check to prevent directory traversal attacks (ensure paths do not contain "../")
        if (file_name.find("..") != std::string::npos) {
            std::cerr << "Warning: Skipping unsafe path containing double-dots: " << file_name << std::endl;
            continue;
        }

        fs::path target_path = dest / file_name;
        uint64_t file_size = parse_octal(header->size, 12);
        
        if (header->typeflag == '5') {
            // Directory
            std::cout << "Extracting directory: " << file_name << std::endl;
            fs::create_directories(target_path);
        } else {
            // Regular file
            std::cout << "Extracting file:      " << file_name << " (" << file_size << " bytes)" << std::endl;
            
            // Ensure parent directory exists
            fs::create_directories(target_path.parent_path());
            
            std::ofstream out_file(target_path, std::ios::binary);
            if (!out_file) {
                std::cerr << "Error: Could not create output file: " << target_path << std::endl;
                // Skip matching bytes inside the tar archive
                uint64_t blocks = (file_size + 511) / 512;
                tar_file.seekg(blocks * 512, std::ios::cur);
                continue;
            }

            uint64_t bytes_left = file_size;
            char copy_buf[512];
            
            while (bytes_left > 0) {
                tar_file.read(copy_buf, 512);
                uint64_t to_write = std::min(bytes_left, static_cast<uint64_t>(512));
                out_file.write(copy_buf, to_write);
                bytes_left -= to_write;
            }
        }
    }

    std::cout << "\nExtraction complete to: " << dest_dir << std::endl;
    return true;
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        std::cout << "POSIX Tar Packer & Unpacker CLI (C++)" << std::endl;
        std::cout << "\nUsage:" << std::endl;
        std::cout << "  tar-packer -c <source_dir_or_file> <archive.tar>  (Create archive)" << std::endl;
        std::cout << "  tar-packer -x <archive.tar> <dest_directory>     (Extract archive)" << std::endl;
        return 1;
    }

    std::string mode = argv[1];
    std::string arg1 = argv[2];
    std::string arg2 = argv[3];

    if (mode == "-c") {
        if (!pack(arg1, arg2)) return 1;
    } else if (mode == "-x") {
        if (!unpack(arg1, arg2)) return 1;
    } else {
        std::cerr << "Error: Invalid mode. Use -c to pack or -x to unpack." << std::endl;
        return 1;
    }

    return 0;
}
