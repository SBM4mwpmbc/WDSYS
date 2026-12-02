#include <iostream>
#include <fstream>
#include <string>
#include <filesystem>
#include <sstream>
#include <cstdlib>
#include <sys/utsname.h>
#include <unistd.h>
#include <vector>

// defines for the STATUS CODES 🗣️🔥
// why the hell is there an emoji? i didnt know that was possible to add
// in code
/* Dictionary:
    DUR - In progress
    CPLT - Complete
    VLDTE - Validate
    CPY - Copy
    INSTL - Install
    ERR - Error */

// when is N and Uzi gonna have babies already ahrfughghghhhhhhhhhhh ikm ,shittijng fdPAHHHHAHRHUGGHHH
// i llvole N and Uzi fnaartt anedfur89finjHUHYUHHHHGHGHGHG8UGHGHHA ARGGHGHGHGHGH HEKP LHELP HELP IM GOING SINSABN EEEEEE

namespace fs = std::filesystem;

std::string target_ssd;
std::vector<std::string> eligible_devices;

constexpr unsigned long long MIN_SSD_SIZE_GB = 48;

int disksetupwriteconfig()
{
    std::cout << "[WDSYS SETUP] Reading SETUP.dat\n" << std::endl;

    std::ofstream setup_file("SETUP.dat");

    if (setup_file.is_open())
    {
      setup_file << "setup-complete";
      setup_file.close();
      printf("Wrote Setup completion marker to disk.\n");
    }
    else
    {
      std::cerr << "Failed to write setup completion marker to disk! You may need to write it manually.\n" << std::endl;
    }
}

int validate_system()
{
    std::cout << "Validating the system...\n" << std::endl;

    //check arch
    struct utsname sysinfo;

    if (uname(&sysinfo) != 0 || std::string(sysinfo.machine) != "aarch64")
    {
      std::cerr << "[WDSYS SETUP] PANIC! CPU Architecture is NOT ARM64!!!\n";
      return 1;
    }
    else
    {
      printf("Architecture is ARM64. Continuing..\n");
    }

    // root privlegies
    if (geteuid() != 0)
    {
      std::cerr << "[WDSYS SETUP] No access to root! Cannot continue.\n";
      return 1;
    }
    else
    {
      printf("Root access. Continuing..\n");
    }

    // required dir
    if (!fs::Exists("/proc") || !fs::exists("/sys") || !fs::exists("/dev"))
    {
      std::cerr << "[WDSYS SETUP] System dir missing.\n";
      return 1;
    }
    else
    {
      printf("System directories found! Continuing..\n");
    }
    
    std::cout << "[WDSYS SETUP] System validated. Continuing setup...\n" << std::endl;
    return 0;
}

std::string get_parent_disk(const std::string& device)
{
  fs::path device_path = fs::path("/dev") / device;

  if (!fs::exists(device_path))
  {
    std::cerr << "[WDSYS SETUP] Device not found: " << device_path << '\n';
    return "";
  }

  fs::path sys_path = fs::path("/sys/class/block") / device;

  if (!fs::exists(sys_path))
  {
    std::cerr << "[WDSYS SETUP] Sysfs device not found: " << device << '\n';
    return "";
  }

  // resolve sysfs symlink
  std::error_code ec;
  fs::path resolved = fs::canonical(sys_path, ec);

  if (ec)
  {
    std::cerr << "[WDSYS SETUP] Failed to resolve device: " << device << '\n';
    return "";
  }

  // a partition has a special file in sysfs dir.
  if (fs::exists(resolved / "partition"))
  {
    resolved = resolved.parent_path();
  }

  std::string parent_disk = resolved.filename().string();

  std::cout << "[WDSYS SETUP] Parent disk of " << device << ": /dev/" << parent_disk << '\n';

  return parent_disk;
}

int detect_ssd()
{
  printf("Scanning storage devices..\n");

  const fs::path device_path = "/sys/block";

  if (!fs::exists(device_path))
  {
    std::cerr << "[WDSYS SETUP] /sys/block ACCESS DENIED\n";
    return 1;
  }

  eligible_devices.clear();

  bool found_device = false;

  for (const auto& entry : fs::directory_iterator(device_path))
  {
    std::string device = entry.path().filename().string();

    // RAM and loop ignoration
    if (device.starts_with("loop") || device.starts_with("ram") || device.starts_with("zram"))
    {
      continue;
    }

    std::ifstream removable_file(entry.path() / "removable");

    std::string removable;

    if (!std::getline(removable_file, removable))
    {
      continue;
    }

    std::ifstream size_file(entry.path() / "size");

    unsigned long long sectors = 0;
    size_file >> sectors;

    // 512-byte sectors reports
    unsigned long long size_bytes = sectors * 512ULL;

    std::cout << "[WDSYS SETUP] Device: /dev/" << device << '\n';
    std::cout << "[WDSYS SETUP] Removable: " << removable << '\n';
    std::cout << "[WDSYS SETUP] Capacity: " << size_bytes / (1024ULL * 1024ULL * 1024ULL) << " GiB\n";

    found_device = true;

    // filter candidates
    if (removable == "1")
    {
      printf("[WDSYS SETUP] Rejected a removable device.\n");
      continue;
    }

    if (size_gib < MIN_SSD_SIZE_GIB)
    {
      printf("[WDSYS SETUP] Rejected: insufficient storage space.\n");
      continue;
    }

    // todo: reject installer USB parent disk, and reject running root fs parent disk.

    eligible_devices.push_back("/dev/" + device);

    printf("[WDSYS SETUP] Eligible installation candidate.\n");
    
  }

  if (!found_device)
  {
    std::cerr << "[WDSYS SETUP] STORAGE DEV NOT DETECTED!\n";
    return 2;
  }

  if (eligible_devices.empty())
  {
    std::cerr << "[WDSYS SETUP] NO ELIGIBLE INSTALLATION DRIVE! Please install an eligible one.\n";
    return 3;
  }

  printf("[WDSYS SETUP] Storage scn cplt.\n");

  return 0;
}
  
int copy_files()
{

}

int finalize_setup(void)
{
    if (copy_files() == CPY_CPLT)
    {
        validate_system();
        read_setup_config();
        validate_setup_config();
        write_setup_mark();
        std::cout << "Verified integrity of hard disk. Exiting finalization function..\n" << std::endl;
        return INSTL_CPLT;
    }
    else
    {
        std::cout << "An unknown error has been encountered.\n" << std::endl;
        return ERR;
    }
}

int main(void)
{
    std::cout << "[WDSYS SETUP] Preparing setup..\n" << std::endl;
    std::cout << "[WDSYS SETUP] Starting setup...\n" << std::endl;
    // Initialize the setup
    int status = validate_system();

    if (status == ERR)
    {
        std::cout << "[WDSYS SETUP] Sys validate failed. Unable to continue\n" << std::endl;
        return ERR;
    }
    
    status = read_setup_config();

    if (status == ERR)
    {
        std::cout << "[WDSYS SETUP] config could not be loaded.\n" << std::endl;
        return ERR;
    }

    status = validate_setup_config();

    if (status == ERR)
    {
        // STOP FUCKING COPYING IT TO E2BIG ARHGHGGHGHHHGGHGHG PLEEAASSEEE
        std::cout << "[WDSYS SETUP] config validation failed\n" << std::endl;
        return ERR;
    }

    status = finalize_setup();

    if (status == ERR)
    {
        std::cout << "Couldnt finialize setup." << std::endl;
    }
    else
    {
        std::cout << "[WDSYS SETUP] Finished setup and installation. Please restart your drone.\n" << std::endl;
        return 2;
    }
}
