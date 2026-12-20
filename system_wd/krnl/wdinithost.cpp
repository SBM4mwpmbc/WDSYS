#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <ctime>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <cerrno>
#include <cstring>

namespace fs = std::filesystem;

struct Service
{
  std::string name;
  std::string location;
  bool essential;
};

std::vector<Service> services;

void RegisterServices()
{
  services.clear();
  
  services.push_back({"digest_reg", "/WDSYS/system_wd/services/digest_reg", true});
  services.push_back({"regmgmt", "/WDSYS/system_wd/services/regmgmt", true});
  services.push_back({"WDSYS_Bot", "/WDSYS/api_sys/char_mind/WDSYS_Bot", true});
}

bool LaunchService(const Service& service)
{
  std::cout << "[WDINITHOST] launching: " << service.name << '\n';

  pid_t pid = fork();

  if (pid < 0)
  {
    std::cerr << "[WDINITHOST] error: fork-fail: " << service.name << " " << strerror(errno) << '\n';
    return false;
  }

  if (pid == 0)
  {
    execl(service.location.c_str(), service.location.c_str(), static_cast<char*>(nullptr));

    std::cerr << "[WDINITHOST] error: exec fail: " << service.name << " " << strerror(errno) << '\n';

    _exit(127);
  }

  return true;
}

bool IsSetupComplete()
{
  std::ifstream file("/WDSYS/system_wd/krnl/SETUP.dat");

  if (!file.is_open())
  {
    return false;
  }

  std::string line;

  while (std::getline(file, line))
  {
    if (line == "setup-complete")
    {
      return true;
    }
  }

  return false;
}

bool LaunchSetup()
{
  Service setupService = {
    "setup",
    "/WDSYS/system_wd/krnl/setup",
    true
  };

  std::cout << "[WDINITHOST] WDSYS setup is incomplete\n";
  std::cout << "[WDINITHOST] launching setup..\n";

  return LaunchService(setupService);
}

bool InitializeServices()
{
  if (!IsSetupComplete())
  {
    return LaunchSetup();
  }

  std::cout << "[WDINITHOST] Setup complete. Starting essential services\n";

  RegisterServices();

  for (const Service& service : services)
  {
    if (service.essential)
    {
      if (!LaunchService(service))
      {
	std::cerr << "[WDINITHOST] error: lnch-srvce fail: " << service.name << '\n';
	return false;
      }
    }
  }

  return true;
}

bool LaunchByName(const std::string& name)
{
  for (const Service& service : services)
  {
    if (service.name == name)
    {
      return LaunchService(service);
    }
  }

  std::cerr << "[WDINITHOST] error: unknown srvc: " << name << '\n';
  return false;
}

bool ChangeDirectory(const std::string& path)
{
  try
  {
    if (!fs::exists(path) || !fs::is_directory(path))
    {
      std::cerr << "[WDINITHOST] error: bad-dir: " << path << '\n';
      return false;
    }

    fs::current_path(path);

    std::cout << "[WDINITHOST] Working dir: " << fs::current_path().string() << '\n';
    return true;
  }
  catch (const fs::filesystem_error& e)
  {
    std::cerr << "[WDINITHOST] error: dir-fail: " << e.what() << '\n';
    return false;
  }
}

void ShowSYSinfo()
{
  std::cout << "\n";
  std::cout << "Operating System: WDSYS (Worker Drone System)\n";
  std::cout << "Working version: V1.0 Pre-Release\n";
  std::cout << "Kernel: Linux, configured for Pi 5 and ARM64\n";
  std::cout << "Arch: ARM64 Raspberry Pi 5\n";
  std::cout << "Srvc Mgr: wdinithost\n";
  std::cout << "Docs: WDSYS github repo, DOCS.md\n";
  std::cout << "\n\n";
}

bool CreateSnapshot()
{
  try
  {
    fs::path source = "/WDSYS";
    fs::path snapshotRoot = "/WDSYS/snapshots";

    if (!fs::exists(source) || !fs::is_directory(source))
    {
      std::cerr << "[WDINITHOST] error: WDSYS dir not-found\n";
      return false;
    }

    fs::create_directories(snapshotRoot);

    auto timestamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());

    std::string snapshotName = "snapshot_" + std::to_string(timestamp);
    fs::path destination = snapshotRoot / snapshotName;

    for (fs::recursive_directory_iterator it(source, fs::directory_options::skip_permission_denied), end; it != end; ++it)
    {
      const auto& entry = *it;
      if (entry.path() == snapshotRoot)
      {
	if (entry.is_directory())
	{
	  it.disable_recursion_pending();
	}

	continue;
      }

      fs::path relative = fs::relative(entry.path(), source);
      fs::path target = destination / relative;

      if (entry.is_directory())
      {
	fs::create_directories(target);
      }
      else if (entry.is_regular_file())
      {
	fs::create_directories(target.parent_path());
	fs::copy_file(entry.path(), target, fs::copy_options::skip_existing);
      }
    }

    std::cout << "[WDINITHOST] Snapshot created: " << destination.string() << '\n';
    return true;
  }
  catch (const fs::filesystem_error& e)
  {
    std::cerr << "[WDINITHOST] error: snap-fail: " << e.what() << '\n';
    return false;
  }
}

void RequestService(const std::string& name)
{
  for (const Service& service : services)
  {
    if (service.name == name)
    {
      std::cout << "[WDINITHOST] Service found! Name: " << service.name << "\nLocation: " << service.location << "\nEssential: " << (service.essential ? "Yes" : "No") << '\n';
      return;
    }
  }

  std::cerr << "[WDINITHOST] error: req-srvc missing: " << name << '\n';
}

void ProcessCommand(const std::string& command)
{
  std::istringstream input(command);

  std::string operation;
  std::string argument;

  input >> operation;
  input >> argument;

  if (operation.empty())
  {
    return;
  }

  if (operation == "lnch")
  {
    if (argument.empty())
    {
      std::cerr << "[WDINITHOST] Usage: lnch <service>\n";
      return;
    }

    LaunchByName(argument);
  }
  else if (operation == "dir")
  {
    if (argument.empty())
    {
      std::cerr << "[WDINITHOST] Usage: dir <filepath>\n";
      return;
    }

    ChangeDirectory(argument);
  }
  else if (operation == "who")
  {
    ShowSYSinfo();
  }
  else if (operation == "snap")
  {
    CreateSnapshot();
  }
  else if (operation == "req")
  {
    if (argument.empty())
    {
      std::cerr << "[WDINITHOST] Usage: req <service>\n";
      return;
    }

    RequestService(argument);
  }
  else
  {
    std::cerr << "[WDINITHOST] Unknown cmd: " << operation << '\n';
  }
}

void CommandLoop()
{
  std::string command;

  std::cout << "[WDINITHOST] cmd interface ready\n";

  while (true)
  {
    std::cout << "wdinithost> ";

    if (!std::getline(std::cin, command))
    {
      break;
    }

    if (command == "exit")
    {
      break;
    }

    if (command.empty())
    {
      continue;
    }

    ProcessCommand(command);
  }
}

int main()
{
  std::cout << "================================\n";
  std::cout << "========= WDINITHOST ===========\n";
  std::cout << "================================\n";

  std::cout << "[WDINITHOST] init..\n";

  if (!InitializeServices())
  {
    std::cerr << "[WDINITHOST] error: init fail or setup-requirement\n";
    return 1;
  }

  std::cout << "[WDINITHOST] srvc launched!\n";
  CommandLoop();
  return 0;
}
