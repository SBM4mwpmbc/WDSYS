#include <iostream>
#include <fstream>
#include <string>
#include <filesystem>
#include <sstream>
#include <cstdlib>
#include <sys/utsname.h>
#include <unistd.h>
#include <vector>
#include <algorithm>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <sys/ioctl.h>
#include <linux/fs.h>
#include <sys/stat.h>
#include <limits>
#include <sys/types.h>
#include <cstdint>
#include <sys/wait.h>
#include <signal.h>
#include <cctype>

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

    return 0;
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
    if (!fs::exists("/proc") || !fs::exists("/sys") || !fs::exists("/dev"))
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

int is_installer_device(const std::string& device, bool& is_installer)
{
  is_installer = false;

  std::ifstream mountinfo("/proc/self/mountinfo");

  if (!mountinfo.is_open())
  {
    std::cerr << "[WDSYS SETUP] Cannot open mountinfo!\n";
    return 1;
  }

  std::vector<std::string> installer_disks;

  std::string line;

  while (std::getline(mountinfo, line))
  {
    std::istringstream stream(line);

    std::string mount_id;
    std::string parent_id;
    std::string major_minor;
    std::string root;
    std::string mount_point;
    std::string options;

    stream >> mount_id >> parent_id >> major_minor >> root >> mount_point >> options;

    if (mount_point != "/" && mount_point != "/media/usb")
    {
      continue;
    }

    std::string separator;

    while (stream >> separator)
    {
      if (separator == "-")
      {
	break;
      }
    }

    if (separator != "-")
    {
      std::cerr << "[WDSYS SETUP] Invalid mountinfo entry!\n";
      return 2;
    }

    std::string filesystem;
    std::string mount_source;
    std::string super_options;

    if (!(stream >> filesystem >> mount_source >> super_options))
    {
      std::cerr << "[WDSYS SETUP] Invalid mount source.\n";
      return 3;
    }


    // installer fs must be EXFAT.
    if (filesystem != "exfat")
    {
      continue;
    }

    // resolve src paths (includes dev disk by- symlinks
    std::error_code ec;

    fs::path resolved_source = fs::canonical(mount_source, ec);

    if (ec)
    {
      std::cerr << "[WDSYS SETUP] Cannot resolve mount source: " << mount_source << '\n';
      return 4;
    }

    std::string root_device = resolved_source.filename().string();
    std::string parent_disk = get_parent_disk(root_device);

    if (parent_disk.empty())
    {
      std::cerr << "[WDSYS SETUP] Cannot identify installer parent disk\n";
      return 5;
    }

    // avoid adding same disk 2x
    if (std::find(installer_disks.begin(), installer_disks.end(), parent_disk) == installer_disks.end())
    {
      installer_disks.push_back(parent_disk);
    }
  }

  if (installer_disks.empty())
  {
    std::cerr << "[WDSYS SETUP] Installer USB not detected\n";
    return 6;
  }

  // installer disks multi are ambiguous
  if (installer_disks.size() > 1)
  {
    std::cerr << "[WDSYS SETUP] Multiple installer disks detected\n";
    return 7;
  }

  // resolve candidate dev
  std::string candidate_disk = get_parent_disk(device);

  if (candidate_disk.empty())
  {
    std::cerr << "[WDSYS SETUP] Cant identify the candidate disk\n";
    return 8;
  }

  is_installer = (candidate_disk == installer_disks.front());

  if (is_installer)
  {
    std::cout << "[WDSYS SETUP] Rejected installer disk: /dev/" << candidate_disk << '\n';
  }

  return 0;
}

int is_root_device(const std::string& device, bool& is_root)
{
  is_root = false;

  std::ifstream mountinfo("/proc/self/mountinfo");

  if (!mountinfo.is_open())
  {
    std::cerr << "[WDSYS SETUP] Cannot open mountinfo\n";
    return 1;
  }

  std::string line;
  bool root_mount_found = false;
  std::string root_device;

  while (std::getline(mountinfo, line))
  {
    std::istringstream stream(line);

    std::string mount_id;
    std::string parent_id;
    std::string major_minor;
    std::string root;
    std::string mount_point;
    std::string options;

    stream >> mount_id >> parent_id >> major_minor >> root >> mount_point >> options;

    if (mount_point != "/")
    {
      continue;
    }

    std::string separator;

    while (stream >> separator)
    {
      if (separator == "-")
      {
	break;
      }
    }

    if (separator != "-")
    {
      std::cerr << "[WDSYS SETUP] Invalid root mount entry\n";
      return 2;
    }

    std::string filesystem;
    std::string mount_source;
    std::string super_options;

    if (!(stream >> filesystem >> mount_source >> super_options))
    {
      std::cerr << "[WDSYS SETUP] Invalid root mount source\n";
      return 3;
    }

    // resolve UUIDS and dev disk by- symlinks again
    std::error_code ec; // FUCK

    fs::path resolved_source = fs::canonical(mount_source, ec);

    if (ec)
    {
      std::cerr << "[WDSYS SETUP] Cannot resolve root fs source: " << mount_source << '\n';
      return 4;
    }

    // ensure source is a dev under /dev
    if (resolved_source.parent_path() != "/dev")
    {
      std::cerr << "[WDSYS SETUP] Unsupported root fs source: " << resolved_source << '\n';
      return 5;
    }

    root_device = resolved_source.filename().string();
    root_mount_found = true;

    break;
  }

  if (!root_mount_found)
  {
    std::cerr << "[WDSYS SETUP] Root mount not found.\n";
    return 6;
  }

  // resolve physical disk containing the root fs
  std::string root_disk = get_parent_disk(root_device);

  if (root_disk.empty())
  {
    std::cerr << "[WDSYS SETUP] Cannot identify root parent disk\n";
    return 7;
  }

  // resolve candidate disk
  std::string candidate_disk = get_parent_disk(device);

  if (candidate_disk.empty())
  {
    std::cerr << "[WDSYS SETUP] Cannot identify candidate disk\n";
    return 8;
  }

  is_root = (candidate_disk == root_disk);

  if (is_root)
  {
    std::cout << "[WDSYS SETUP] Rejected running root disk: /dev/" << candidate_disk << '\n';
  }

  return 0;
}

int detect_ssd()
{
  printf("[WDSYS SETUP] Scanning storage devices..\n");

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

    // ram, loop, and zram ignoration
    if (device.starts_with("loop") || device.starts_with("ram") || device.starts_with("zram"))
    {
      continue;
    }

    found_device = true;

    std::cout << "\n[WDSYS SETUP] Inspecting /dev/" << device << '\n';

    // read removable statuses
    std::ifstream removable_file(entry.path() / "removable");

    std::string removable;

    if (!std::getline(removable_file, removable))
    {
      std::cerr << "[WDSYS SETUP] Cannot read removable status\n";
      continue;

    }

    // read dev capacity
    std::ifstream size_file(entry.path() / "size");

    unsigned long long sectors = 0;

    if (!(size_file >> sectors))
    {
      std::cerr << "[WDSYS SETUP] Cannot read dev capacity\n";
      continue;
    }

    // linux block dev size report is 512bt sectors
    unsigned long long size_bytes = sectors * 512ULL;
    unsigned long long size_gib = size_bytes / (1024ULL * 1024ULL * 1024ULL);

    std::cout << "[WDSYS SETUP] Removable: " << removable << '\n';
    std::cout << "[WDSYS SETUP] Capacity: " << size_gib << " GiB\n";

    // SAFETY CHECK 1: Reject installer USB

    bool installer_device = false;

    if (is_installer_device(device, installer_device) != 0)
    {
      std::cerr << "[WDSYS SETUP] Installer device identity check failed.\n" << "[WDSYS SETUP] Aborting storage scan to prevent damage.\n";

      eligible_devices.clear();
      return 4;
    }

    if (installer_device)
    {
      printf("Rejected installer USB\n");
      continue;
    }

    // SAFETY CHECK 2: Rejecting running root fs
    bool root_device = false;

    if (is_root_device(device, root_device) != 0)
    {
      std::cerr << "[WDSYS SETUP] Root device identity check failed.\n" << "[WDSYS SETUP] Aborting storage scan to prevent damage.\n";
      eligible_devices.clear();
      return 5;
    }

    if (root_device)
    {
      printf("[WDSYS SETUP] Rejected running root disk\n");
      continue;
    }

    // if drive is under 48gb, it rejects it
    // SAFETY CHECK 3: minimum storage capacity

    if (size_gib < MIN_SSD_SIZE_GB)
    {
      printf("[WDSYS SETUP] Rejected drive/s: insufficient storage capacity.\n");
      continue;
    }

    // device passed all checks

    eligible_devices.push_back("/dev/" + device);

    printf("[WDSYS SETUP] Eligible installation candidate\n");
  }

  if (!found_device)
  {
    std::cerr << "[WDSYS SETUP] STORAGE DEV NOT DETECTED!\n";
    return 2;
  }

  if (eligible_devices.empty())
  {
    std::cerr << "[WDSYS SETUP] NO ELIGIBLE INSTALLATION DRIVE!!!\n";
    return 3;
  }

  printf("\n[WDSYS SETUP] Storage scan complete.\n");
  std::cout << "[WDSYS SETUP] Eligible devices: " << eligible_devices.size() << '\n';
  return 0;
}

int validate_target(const std::string& device)
{
  printf("\n[WDSYS SETUP] Validating target device\n");

  // check if dev path is valid
  if (device.empty())
  {
    std::cerr << "[WDSYS SETUP] error: empty target device\n";
    return 1;
  }

  fs::path device_path(device);

  if (device_path.parent_path() != "/dev" || !fs::exists(device_path))
  {
    std::cerr << "[WDSYS SETUP] error: invalid target device\n";
    return 2;
  }

  // ensure device was eligible

  if (std::find(eligible_devices.begin(), eligible_devices.end(), device) == eligible_devices.end())
  {
    std::cerr << "[WDSYS SETUP] error: dev not eligible\n";
    return 3;
  }

  std::string device_name = device_path.filename().string();

  // recheck installer-dev protection
  bool installer_device = false;

  if (is_installer_device(device_name, installer_device) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: verify installer-dev fail\n";
    return 4;
  }

  if (installer_device)
  {
    std::cerr << "[WDSYS SETUP] error: installer-dev confi target\n";
    return 5;
  }

  // recheck root-dev protection

  bool root_device = false;

  if (is_root_device(device_name, root_device) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: root-dev verify fail\n";
    return 6;
  }

  if (root_device)
  {
    std::cerr << "[WDSYS SETUP] error: root-dev confi target\n";
    return 7;
  }

  // verify min capacity
  fs::path size_path = fs::path("/sys/block") / device_name / "size";

  std::ifstream size_file(size_path);
  unsigned long long sectors = 0;

  if (!size_file || !(size_file >> sectors))
  {
    std::cerr << "[WDSYS SETUP] error: bad dev capacity read\n";
    return 8;
  }

  unsigned long long size_bytes = sectors * 512ULL;
  unsigned long long size_gib = size_bytes / (1024ULL * 1024ULL * 1024ULL);

  if (size_gib < MIN_SSD_SIZE_GB)
  {
    std::cerr << "[WDSYS SETUP] error: min capacity not met confi target\n";
    return 9;
  }

  // validation complete
  printf("\n");
  printf("[WDSYS SETUP] Target validation complete.\n");
  std::cout << "[WDSYS SETUP] Target: " << device << '\n';
  std::cout << "[WDSYS SETUP] Capacity: " << size_gib << " GiB\n";

  return 0;
}

int CONFI_BEFOR()
{
    std::cout << "\n";
    std::cout << "============================================\n";
    std::cout << "                !! WARNING !!\n";
    std::cout << "============================================\n";
    std::cout << "This is a dangerous procedure.\n";
    std::cout << "Continuing will completely erase the target drive.\n";
    std::cout << "If you DO NOT want to proceed, shut down your Pi now.\n";
    std::cout << "Installation will begin in 30 seconds.\n";
    std::cout << "============================================\n";

    std::time_t start_time = std::time(nullptr);

    while (true)
    {
      std::time_t current_time = std::time(nullptr);
      double elapsed = std::difftime(current_time, start_time);

      if (elapsed >= 30)
      {
	break;
      }

      int remaining = 30 - static_cast<int>(elapsed);

      std::cout << "\r[WDSYS SETUP] Starting in " << remaining << " seconds. " << std::flush;

      sleep(1);
    }

    std::cout << "\n[WDSYS SETUP] Confirmed.\n";
    std::cout << "[WDSYS SETUP] You may now leave. We will take care of this. Do not turn off your Pi.\n";

    return 0;
}

std::string get_partition_path(const std::string& device, int partition)
{
  if (partition < 1)
  {
    return "";
  }

  std::string name = fs::path(device).filename().string();

  if (name.find("nvme") == 0 || name.find("mmcblk") == 0)
  {
    return device + "p" + std::to_string(partition);
  }

  return device + std::to_string(partition);
}

bool is_mounted(const std::string& device)
{
  std::ifstream mounts("/proc/self/mounts");
  std::string source, target, filesystem, options;
  int dump, pass;

  while (mounts >> source >> target >> filesystem >> options >> dump >> pass)
  {
    if (source == device)
    {
      return true;
    }
  }

  return false;
}

// u o

bool WipeDrivePOSIX(const char* devicePath)
{
  std::cout << "\n[WDSYS SETUP] Preparing drive wiping..\n";

  // check the supplied paths bastard!
  if (devicePath == nullptr || target_ssd.empty())
  {
    std::cerr << "[WDSYS SETUP] error: bad dev-target\n";
    return false;
  }

  // make sure requested devices matches selection
  if (target_ssd != devicePath)
  {
    std::cerr << "[WDSYS SETUP] secure error: dev-target mismatch\n";
    return false;
  }

  // revalidate selected target
  if (validate_target(target_ssd) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: target validation fail\n";
    return false;
  }

  // open target device
  int fd = open(devicePath, O_RDWR | O_CLOEXEC);

  if (fd < 0)
  {
    std::cerr << "[WDSYS SETUP] error: dev-target openfail: " << strerror(errno) << '\n';
    return false;
  }

  // verify block device
  struct stat device_info {};

  if (fstat(fd, &device_info) != 0 || !S_ISBLK(device_info.st_mode))
  {
    std::cerr << "[WDSYS SETUP] error: dev-target not block device\n";
    close(fd);
    return false;
  }

  // retrieve device capacity
  unsigned long long capacity = 0;

  if (ioctl(fd, BLKGETSIZE64, &capacity) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: dev-capac retrieval fail: " << strerror(errno) << '\n';
    close(fd);
    return false;
  }

  std::cout << "[WDSYS SETUP] TARGET: " << devicePath << '\n' << "[WDSYS SETUP] CAPACITY: " << capacity << " bytes\n";

  // wipe drive
  uint64_t range[2] = { 0, capacity };

  if (ioctl(fd, BLKSECDISCARD, range) < 0)
  {
    std::cerr << "[WDSYS SETUP] error: BLKSECDISCARD ioctl fail: " << strerror(errno) << '\n';
    close(fd);
    return false;
  }
  else
  {
    printf("[WDSYS SETUP] Drive Wiping  complete. Preparing to create partition tables..\n");
  }

  // close target device
  if (close(fd) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: dev-target fdclose fail: " << strerror(errno) << '\n';
    return false;
  }

  printf("[WDSYS SETUP] Drive preparation completed!!\n");
  printf("[WDSYS SETUP] Proceeding to partition the drive..\n");

  return true;
}

bool CREATE_PARTITIONS()
{
  // validate selected target
  if (target_ssd.empty() || validate_target(target_ssd) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: bad partition-target\n";
    return false;
  }

  // ensure target aint mounted lmao fuck
  if (is_mounted(target_ssd))
  {
    std::cerr << "[WDSYS SETUP] error: dev-target mounted\n";
    return false;
  }

  // partition layout
  const std::string partition_script =
    "label: gpt\n"
    "unit: MiB\n"
    "\n"
    "start=1, size=512, type=c\n"
    "type=linux\n";

  std::cout << "[WDSYS SETUP] TARGET: " << target_ssd << '\n';
  std::cout << "[WDSYS SETUP] LAYOUT: GPT / 512 MiB BOOT / ROOT remainder\n";

  // exc sfdisk
  int pipefd[2];

  if (pipe(pipefd) == -1)
  {
    std::cerr << "[WDSYS SETUP] error: partition pipe cret fail: " << strerror(errno) << '\n';
    return false;
  }

  pid_t pid = fork();

  if (pid < 0)
  {
    std::cerr << "[WDSYS SETUP] error: partition prcss cret fail: " << strerror(errno) << '\n';
    close(pipefd[0]);
    close(pipefd[1]);
    return false;
  }

  if (pid == 0)
  {
    // child prcss
    close(pipefd[1]);

    if (dup2(pipefd[0], STDIN_FILENO) == -1)
    {
      _exit(126);
    }

    close(pipefd[0]);

    execlp("sfdisk", "sfdisk", "--wipe", "always", target_ssd.c_str(), static_cast<char*>(nullptr));

    _exit(127);
  }

  // prnt prcss
  close(pipefd[0]);

  const std::string partition_script =
    "label: gpt\n"
    "unit: sectors\n"
    "start=2048, size=1048576, type=c12a7328-f81f-11d2-ba4b-00a0c93ec93b, name=\"WDSYS_BOOT\"\n"
    "type=linux, name=\"WDSYS_ROOT\"\n";

  size_t written = 0;

  while (written < partition_script.size())
  {
    ssize_t result = write(pipefd[1], partition_script.data() + written, partition_script.size() - written);

    if (result < 0)
    {
      if (errno == EINTR)
      {
	continue;
      }

      std::cerr << "[WDSYS SETUP] error: partition script write fail: " << strerror(errno) << '\n';
      break;
    }

    written += static_cast<size_t(result);
  }

  close(pipefd[1]);

  int status = 0;

  while (waitpid(pid, &status, 0) < 0)
  {
    if (errno == EINTR)
    {
      continue;
    }

    std::cerr << "[WDSYS SETUP] error: sfdisk wait fail: " << strerror(errno) << '\n';
    return false;
  }

  if (written != partition_script.size() || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: partition cret fail\n";
    return false;
  }

  std::cout << "[WDSYS SETUP] GPT partition table created! Formatting fs..\n";

  return true;
}

bool run_program(const std::vector<std::string>& args)
{
  if (args.empty())
  {
    return false;
  }

  pid_t pid = fork();

  if (pid < 0)
  {
    std::cerr << "[WDSYS SETUP] error: prcss cret fail: " << strerror(errno) << '\n';
    return false;
  }

  if (pid == 0)
  {
    std::vector<char*> argv;

    for (const auto& arg : args)
    {
      argv.push_back(const_cast<char*>(arg.c_str()));
    }

    argv.push_back(nullptr);
    execvp(argv[0], argv.data());

    std::cerr << "[WDSYS SETUP] error: exec fail: " << strerror(errno) << '\n';

    _exit(127);
  }

  int status = 0;

  while (waitpid(pid, &status, 0) < 0)
  {
    if (errno == EINTR)
    {
      continue;
    }

    std::cerr << "[WDSYS SETUP] error: prcss wait fail: " << strerror(errno) << '\n';
    return false;
  }

  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool FORMAT_FILESYSTEMS()
{
  // validate selected target
  if (target_ssd.empty() || validate_target(target_ssd) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: bad format-target\n";
    return false;
  }

  // resolve partition paths
  const std::string boot_partition = get_partition_path(target_ssd, 1);
  const std::string root_partition = get_partition_path(target_ssd, 2);

  std::cout << "[WDSYS SETUP] BOOT: " << boot_partition << '\n';
  std::cout << "[WDSYS SETUP] ROOT: " << root_partition << '\n';

  // verify partition devices actually exists instead of fucking around
  struct stat boot_info {};
  struct stat root_info {};

  if (stat(boot_partition.c_str(), &boot_info) != 0 || stat(root_partition.c_str(), &root_info) != 0 || !S_ISBLK(boot_info.st_mode) || !S_ISBLK(root_info.st_mode))
  {
    std::cerr << "[WDSYS SETUP] error: bad dev-partition\n";
    return false;
  }

  // verify both partitions belong to the selected device
  const std::string target_name = fs::path(target_ssd).filename().string();

  if (get_parent_disk(fs::path(boot_partition).filename().string()) != target_name || get_parent_disk(fs::path(root_partition).filename().string()) != target_name)
  {
    std::cerr << "[WDSYS SETUP] error: partition-prnt mismatch\n";
    return false;
  }

  // ensure partitions are not mounted
  if (is_mounted(boot_partition) || is_mounted(root_partition))
  {
    std::cerr << "[WDSYS SETUP] error: partition-target mounted\n";
    return false;
  }

  // format boot partition
  printf("[WDSYS SETUP] Formatting WDSYS_BOOT. fs: FAT32\n");

  if (!run_program({"mkfs.fat", "-F", "32", "-n", "WDSYS_BOOT", boot_partition}))
  {
    std::cerr << "[WDSYS SETUP] error: WDSYS_BOOT format fail\n";
    return false;
  }

  std::cout << "[WDSYS SETUP] WDSYS_BOOT formatted\n";

  // format root partition
  printf("[WDSYS SETUP] Formatting WDSYS_ROOT. fs: ext4\n");

  if (!run_program({"mkfs.ext4", "-F", "-L", "WDSYS_ROOT", root_partition}))
  {
    std::cerr << "[WDSYS SETUP] error: WDSYS_ROOT format fail\n";
    return false;
  }

  std::cout << "[WDSYS SETUP] WDSYS_ROOT formatted.\n" << "[WDSYS SETUP] fs formatting complete!\n";

  return true;
}

bool IMPORT_BOOT_PARTITIONFILES()
{
  printf("\n[WDSYS SETUP] Importing boot files..\n");

  const std::string source = "/boot/";
  const std::string destination = "/mnt/wdsys_boot/";

  // validate src dir
  if (!fs::exists(source) || !fs::is_directory(source))
  {
    std::cerr << "[WDSYS SETUP] error: boot src dir missing\n";
    return false;
  }

  // validate destination dir
  if (!fs::exists(destination) || !fs::is_directory(destination))
  {
    std::cerr << "[WDSYS SETUP] error: boot dest no-exist\n";
    return false;
  }

  // ensure desti is mounted
  if (!is_mounted("/mnt/wdsys_boot"))
  {
    std::cerr << "[WDSYS SETUP] error: boot-partition no-mount\n";
    return false;
  }

  std::cout << "[WDSYS SETUP] SOURCE: " << source << '\n';
  std::cout << "[WDSYS SETUP] DESTINATION: " << destination << '\n';

  // copy boot files
  if (!run_program({"cp", "-a", source + ".", destination}))
  {
    std::cerr << "[WDSYS SETUP] error: bootfile import fail\n";
    return false;
  }

  // verify important boot files
  const std::vector<std::string> required_files =
  {
    "config.txt",
    "cmdline.txt",
    "kernel_2712.img",
    "initramfs.img"
  };

  for (const auto& file : required_files)
  {
    if (!fs::exists(fs::path(destination) / file))
    {
      std::cerr << "[WDSYS SETUP] error: bootfile missing: " << file << '\n';
      return false;
    }
  }

  printf("[WDSYS SETUP] Boot files imported successfully.");
  return true;
}

bool ROOTFS_EXTR()
{
  printf("\n[WDSYS SETUP] Extracting rootfs. fs:ext4\n");

  const std::string source = "/rootfs.tar";
  const std::string destination = "/mnt/wdsys_root";

  //validate archive

  if (!fs::exists(source) || !fs::is_regular_file(source))
  {
    std::cerr << "[WDSYS SETUP] error: rootfs archiv missing\n";
    return false;
  }

  if (access(source.c_str(), R_OK) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: rootfs archiv unreadab\n";
    return false;
  }

  // validate destination
  if (!fs::exists(destination) || !fs::is_directory(destination))
  {
    std::cerr << "[WDSYS SETUP] error: rootfs desti unavail\n";
    return false;
  }

  if (!is_mounted(destination))
  {
    std::cerr << "[WDSYS SETUP] error: root-partition nomount\n";
    return false;
  }

  std::cout << "[WDSYS SETUP] SOURCE: " << source << '\n';
  std::cout << "[WDSYS SETUP] DESTINATION: " << destination << '\n';


  // extract
  if (!run_program({"tar", "--extract", "--file=" + source, "--directory=" + destination}))
  {
    std::cerr << "[WDSYS SETUP] error: rootfs extr fail\n";
    return false;
  }

  // basic extr verification
  if (!fs::exists(fs::path(destination) / "etc"))
  {
    std::cerr << "[WDSYS SETUP] error: rootfs verify fail\n";
    return false;
  }

  printf("[WDSYS SETUP] rootfs extracted\n");

  return true;
}

bool WDSYSROOT_IMPORT()
{
  printf("\n[WDSYS SETUP] Importing WDSYS..\n");

  const std::string source = "/WDSYS";
  const std::string destination = "/mnt/wdsys_root/WDSYS";
  const std::string root_mount = "/mnt/wdsys_root";

  // validate source
  if (!fs::exists(source) || !fs::is_directory(source))
  {
    std::cerr << "[WDSYS SETUP] error: WDSYS src dir missing\n";
    return false;
  }

  // validate root desti
  if (!fs::exists(root_mount) || !fs::is_directory(root_mount))
  {
    std::cerr << "[WDSYS SETUP] error: root desti unavail\n";
    return false;
  }

  if (!is_mounted(root_mount))
  {
    std::cerr << "[WDSYS SETUP] error: root-partition nomount\n";
    return false;
  }

  // prevent accidental overwrite
  // its time to go into overdrive, bitch!
  if (fs::exists(destination))
  {
    std::cerr << "[WDSYS SETUP] error: WDSYS desti alrexist\n";
    return false;
  }

  std::cout << "[WDSYS SETUP] SOURCE: " << source << '\n';
  std::cout << "[WDSYS SETUP] DESTINATION: " << destination << '\n';

  // import WDSYS
  if (!run_program({"cp", "-a", source, root_mount}))
  {
    std::cerr << "[WDSYS SETUP] error: WDSYS import fail\n";
    return false;
  }

  // verify important dir
  const std::vector<std::string> required_directories =
  {
    "system_wd",
    "metadata",
    "api_sys"
  };

  for (const auto& directory : required_directories)
  {
    if (!fs::exists(fs::path(destination) / directory) || !fs::is_directory(fs::path(destination) / directory))
    {
      std::cerr << "[WDSYS SETUP] error: missing WDSYS dir: " << directory << '\n';
      return false;
    }
  }

  printf("[WDSYS SETUP] WDSYS imported.\n");
  return true;
}

bool get_partition_uuid(const std::string& device, std::string& uuid)
{
  int pipefd[2];

  if (pipe(pipefd) != 0)
  {
    return false;
  }

  pid_t pid = fork();

  if (pid < 0)
  {
    close(pipefd[0]);
    close(pipefd[1]);
    return false;
  }

  if (pid == 0)
  {
    close(pipefd[0]);

    if (dup2(pipefd[1], STDOUT_FILENO) < 0)
    {
      _exit(127);
    }

    close(pipefd[1]);

    char* args[] = {
      const_cast<char*>("blkid"),
      const_cast<char*>("-s"),
      const_cast<char*>("UUID"),
      const_cast<char*>("-o"),
      const_cast<char*>("value"),
      const_cast<char*>(device.c_str()),
      nullptr
    };

    execvp("blkid", args);
    _exit(127);
  }

  close(pipefd[1]);

  uuid.clear();
  char buffer[128];
  ssize_t bytes_read;

  while ((bytes_read = read(pipefd[0], buffer, sizeof(buffer))) > 0)
  {
    uuid.append(buffer, bytes_read);
  }

  bool read_ok = bytes_read == 0;
  close(pipefd[0]);

  int status = 0;
  pid_t result;

  do
  {
    result = waitpid(pid, &status, 0);
  }
  while (result < 0 && errno == EINTR);

  if (!read_ok || result < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
  {
    return false;
  }

  // remove trailing newlines
  while (!uuid.empty() && std::isspace(static_cast<unsigned char>(uuid.back())))
  {
    uuid.pop_back();
  }

  return !uuid.empty();
}

bool GENERATE_FSTAB()
{
  printf("\n[WDSYS SETUP] /etc/fstab cret\n");

  const std::string root_mount = "/mnt/wdsys_root";
  const std::string boot_mount = "/mnt/wdsys_boot";

  if (target_ssd.empty() || validate_target(target_ssd) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: bad installation-target\n";
    return false;
  }

  const std::string root_partition = get_partition_path(target_ssd, 2);
  const std::string boot_partition = get_partition_path(target_ssd, 1);

  // verify that correct partitions are mnted at their desti
  if (!run_program({"findmnt", "--noheadings", "--source", root_partition, "--target", root_mount}))
  {
    std::cerr << "[WDSYS SETUP] error: root-partition mnt mismatch\n";
    return false;
  }

  if (!run_program({"findmnt", "--noheadings", "--source", boot_partition, "--target", boot_mount}))
  {
    std::cerr << "[WDSYS SETUP] error: boot-partition mnt mismatch\n";
    return false;
  }

  // retrieve fs uuids
  std::string root_uuid;
  std::string boot_uuid;

  if (!get_partition_uuid(root_partition, root_uuid))
  {
    std::cerr << "[WDSYS SETUP] error: retrieval of root uuid fail\n";
    return false;
  }

  if (!get_partition_uuid(boot_partition, boot_uuid))
  {
    std::cerr << "[WDSYS SETUP] error: retrieval of boot uuid fail\n";
    return false;
  }

  // validate uuid char
  auto valid_uuid = [](const std::string& uuid)
  {
    return !uuid.empty() && std::all_of(uuid.begin(), uuid.end(), [](unsigned char c)
    {
      return std::isxdigit(c) || c == '-';
    });
  };

  if (!valid_uuid(root_uuid) || !valid_uuid(boot_uuid))
  {
    std::cerr << "[WDSYS SETUP] error: bad fs uuid\n";
    return false;
  }

  // verify /etc exists
  const fs::path etc_directory = fs::path(root_mount) / "etc";

  if (!fs::exists(etc_directory) || !fs::is_directory(etc_directory))
  {
    std::cerr << "[WDSYS SETUP] error: /etc dir missing\n";
    return false;
  }

  // generate fstab
  const fs::path fstab_path = etc_directory / "fstab";
  const fs::path temp_path = etc_directory / "fstab.wdsys-tmp";

  std::ofstream fstab(temp_path);

  if (!fstab)
  {
    std::cerr << "[WDSYS SETUP] error: fstab cret fail\n";
    return false;
  }

  fstab << "# WDSYS fs table\n";
  fstab << "# gen by WDSYS setup\n\n";
  fstab << "UUID=" << root_uuid << " / ext4 defaults,noatime 0 1\n";
  fstab << "UUID=" << boot_uuid << " /boot vfat defaults 0 2\n";

  fstab.close();

  if (!fstab)
  {
    std::cerr << "[WDSYS SETUP] error: fstab write fail\n";
    fs::remove(temp_path);
    return false;
  }

  // replace old fstab

  std::error_code ec;
  fs::rename(temp_path, fstab_path, ec);

  if (ec)
  {
    std::cerr << "[WDSYS SETUP] error: install fstab fail: " << ec.message() << '\n';
    fs::remove(temp_path);
    return false;
  }

  std::cout << "[WDSYS SETUP] ROOT UUID: " << root_uuid << '\n';
  std::cout << "[WDSYS SETUP] BOOT UUID: " << boot_uuid << '\n';
  printf("[WDSYS SETUP] /etc/fstab generated\n");

  return true;
}

bool finalize_setup()
{
  printf("[WDSYS SETUP] Hi. We're getting things ready. This may take a moment. Don't turn off your Pi.");

  const std::string root_mount = "/mnt/wdsys_root";
  const std::string boot_mount = "/mnt/wdsys_boot";

  // validate installation target
  if (target_ssd.empty() || validate_target(target_ssd) != 0)
  {
    std::cerr << "[WDSYS SETUP] error: bad install-target\n";
    return false;
  }

  const std::string root_partition = get_partition_path(target_ssd, 2);
  const std::string boot_partition = get_partition_path(target_ssd, 1);

  // verify mnt locat
  if (!run_program({"findmnt", "--noheadings", "--source", root_partition, "--target", root_mount}))
  {
    std::cerr << "[WDSYS SETUP] error: root-partition mnt verify fail\n";
    return false;
  }

  if (!run_program({"findmnt", "--noheadings", "--source", boot_partition, "--target", boot_mount}))
  {
    std::cerr << "[WDSYS SETUP] error: boot-partition mnt verify fail\n";
    return false;
  }

  printf("[WDSYS SETUP] Partition mounts verified\n");

  // verify rootfs
  const fs::path root_path = root_mount;

  const std::vector<std::string> required_root_directories =
  {
    "etc",
    "usr",
    "WDSYS"
  };

  for (const auto& directory : required_root_directories)
  {
    const fs::path check_path = root_path / directory;

    if (!fs::exists(check_path) || !fs::is_directory(check_path))
    {
      std::cerr << "[WDSYS SETUP] error: root-dir missing: " << directory << '\n';
      return false;
    }
  }

  printf("[WDSYS SETUP] rootfs verified\n");

  // verify WDSYS dir
  const fs::path wdsys_path = root_path / "WDSYS";

  const std::vector<std::string> required_wdsys_directories =
  {
    "system_wd",
    "api_sys",
    "metadata",
    "gui"
  };

  for (const auto& directory : required_wdsys_directories)
  {
    const fs::path check_path = wdsys_path / directory;

    if (!fs::exists(check_path) || !fs::is_directory(check_path))
    {
      std::cerr << "[WDSYS SETUP] error: WDSYS compo missing: " << directory << '\n';
      return false;
    }
  }

  printf("[WDSYS SETUP] WDSYS-dir verified\n");

  // verify boot-files
  const std::vector<std::string> required_boot_files =
  {
    "config.txt",
    "cmdline.txt",
    "kernel_2712.img",
    "initramfs.img"
  };

  for (const auto& file : required_boot_files)
  {
    const fs::path check_path = fs::path(boot_mount) / file;

    if (!fs::exists(check_path) || !fs::is_regular_file(check_path))
    {
      std::cerr << "[WDSYS SETUP] error: boot-file missing: " << file << '\n';
      return false;
    }
  }

  printf("[WDSYS SETUP] boot-files verified\n");

  // generate fs table
  if (!GENERATE_FSTAB())
  {
    std::cerr << "[WDSYS SETUP] error: FSTAB gen-cret fail\n";
    return false;
  }

  printf("[WDSYS SETUP] fs config complete\n");

  // write installation completion marker
  disksetupwriteconfig();

  return true;
}

int main()
{
  std::cout << '\n';
  std::cout << "============================================\n";
  std::cout << "    WDSYS SETUP AND INSTALLATION WIZARD\n";
  std::cout << "============================================\n\n";

  printf("[WDSYS SETUP] Validating the installer enviroment..");
  printf("[WDSYS SETUP] !!WARNING!! Please keep this installer supervised otherwise said so.");

  if (validate_system() != 0)
  {
    std::cerr << "[WDSYS SETUP] System validation failed. Aborting. Maybe try again?\n";
    return 1;
  }

  printf("Detecting eligible installation drives..\n");
  if (detect_ssd() != 0)
  {
    std::cerr << "[WDSYS SETUP] Storage detection failed. Aborting. Maybe add an SSD?\n";
    return 1;
  }

  std::cout << "\n[WDSYS SETUP] Available installation drives:\n";

  for (size_t i = 0; i < eligible_devices.size(); ++i)
  {
    std::cout << "  [" << i + 1 << "]  " << eligible_devices[i] << '\n';
  }

  size_t selection = 0;

  std::cout << "\n[WDSYS SETUP] Enter the drive number to install WDSYS onto: ";

  if (!(std::cin >> selection))
  {
    std::cerr << "[WDSYS SETUP] Invalid input. Maybe you made a typo?\n";
    return 1;
  }

  if (selection < 1 || selection > eligible_devices.size())
  {
    std::cerr << "[WDSYS SETUP] Invalid drive selection. Maybe try selecting a different drive?\n";
    return 1;
  }

  target_ssd = eligible_devices[selection - 1];

  std::cout << "\n[WDSYS SETUP] Selected target: " << target_ssd << '\n';

  // revalidate
  if (validate_target(target_ssd) != 0)
  {
    std::cerr << "[WDSYS SETUP] Target validation failed. Maybe try again?\n";
    return 1;
  }

  if (CONFI_BEFOR() != 0)
  {
    std::cerr << "[WDSYS SETUP] Confirmation failed. Maybe try again?\n";
    return 1;
  }

  // prepare selected drive
  if (!WipeDrivePOSIX(target_ssd.c_str()))
  {
    std::cerr << "[WDSYS SETUP] Drive preparation failed. Maybe check your SSD then redo?\n";
    return 1;
  }

  if (!CREATE_PARTITIONS())
  {
    std::cerr << "[WDSYS SETUP] Partition creation failed. Maybe retry?\n";
    return 1;
  }

  if (!FORMAT_FILESYSTEMS())
  {
    std::cerr << "[WDSYS SETUP] FS formatting failed. Maybe check your flash drive and try again?";
    return 1;
  }

  std::cout << "\n[WDSYS SETUP] Preparing mount directories.\n";

  std::error_code ec;

  fs::create_directories("/mnt/wdsys_boot", ec);

  if (ec)
  {
    std::cerr << "[WDSYS SETUP] Failed to create boot mount directory: " << ec.message() << " Maybe check the boot partition and redo?" << '\n';
    return 1;
  }

  const std::string boot_partition = get_partition_path(target_ssd, 1);
  const std::string root_partition = get_partition_path(target_ssd, 2);

  std::cout << "[WDSYS SETUP] Mounting boot partition..\n";

  if (!run_program({"mount", boot_partition, "/mnt/wdsys_boot"}))
  {
    std::cerr << "[WDSYS SETUP] Boot partition mount failed. Maybe redo?\n";
    return 1;
  }

  std::cout << "[WDSYS SETUP] Mounting root partition..\n";

  if (!run_program({"mount", root_partition, "/mnt/wdsys_root"}))
  {
    std::cerr << "[WDSYS SETUP] Root partition mount failed. Maybe retry?\n";

    run_program({"umount", "/mnt/wdsys_boot"});
    return 1;
  }

  if (!IMPORT_BOOT_PARTITIONFILES())
  {
    std::cerr << "[WDSYS SETUP] Boot file import failed. Maybe check files on flash drive and redo?\n";
    return 1;
  }

  if (!ROOTFS_EXTR())
  {
    std::cerr << "[WDSYS SETUP] ROOTFS extraction failed. Maybe check files on flash drive and redo?\n";
    return 1;
  }

  if (!WDSYSROOT_IMPORT())
  {
    std::cerr << "[WDSYS SETUP] WDSYSROOT import failed. Maybe check files on flash drive and redo?\n";
    return 1;
  }

  if (!finalize_setup())
  {
    std::cerr << "[WDSYS SETUP] Finalization failed. Maybe try again?\n";
    return 1;
  }

  std::cout << "\n[WDSYS SETUP] Flushing fs writes..\n";

  sync();

  std::cout << "[WDSYS SETUP] Unmounting installed filesystems.\n";

  if (!run_program({"umount", "/mnt/wdsys_boot"}))
  {
    std::cerr << "[WDSYS SETUP] Boot partition unmount failed. Maybe retry?\n";
    return 1;
  }

  if (!run_program({"umount", "/mnt/wdsys_root"}))
  {
    std::cerr << "[WDSYS SETUP] Root partition unmount failed. Maybe retry?\n";
    return 1;
  }

  std::cout << '\n';
  std::cout << "[WDSYS SETUP] =================================\n";
  std::cout << "[WDSYS SETUP] WDSYS Installation complete!\n";
  std::cout << "[WDSYS SETUP] Please remove the WDSYS flash drive\n";
  std::cout << "[WDSYS SETUP] and restart your Pi.\n";
  std::cout << "[WDSYS SETUP] =================================\n";

  return 0;
}
