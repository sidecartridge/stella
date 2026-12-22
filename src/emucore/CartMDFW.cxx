//============================================================================
//
//   SSSS    tt          lll  lll
//  SS  SS   tt           ll   ll
//  SS     tttttt  eeee   ll   ll   aaaa
//   SSSS    tt   ee  ee  ll   ll      aa
//      SS   tt   eeeeee  ll   ll   aaaaa  --  "An Atari 2600 VCS Emulator"
//  SS  SS   tt   ee      ll   ll  aa  aa
//   SSSS     ttt  eeeee llll llll  aaaaa
//
// Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony
// and the Stella Team
//
// See the file "License.txt" for information on usage and redistribution of
// this file, and for a DISCLAIMER OF ALL WARRANTIES.
//============================================================================

#include <atomic>
#include <mutex>

#ifndef BSPF_WINDOWS
  #include <dlfcn.h>
#endif

#include "CartMDFW.hxx"
#include "Settings.hxx"
#include "System.hxx"
#include "exception/FatalEmulationError.hxx"

namespace {
  constexpr size_t IMAGE_SIZE = 4_KB;

  // Set by the board, from any of its threads. There is one console, so one
  // board, at a time.
  std::mutex ourEndLock;
  std::atomic<int> ourEndCode{0};
  string ourEndReason;

  void boardLog(const char* line)
  {
    // One write, as the board has threads
    cerr << ("md: " + string{line} + '\n') << std::flush;
  }

  void boardEndRun(int code, const char* why)
  {
    const std::lock_guard<std::mutex> lock(ourEndLock);
    if(ourEndCode == 0)
    {
      ourEndReason = why ? why : "";
      // The rest are Stella's own, or do not fit an exit status
      ourEndCode = code >= EMUMD2600_END_BOOSTER && code <= 99 ? code : EMUMD2600_END_FAULT;
    }
  }
}  // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool CartridgeMDFW::isMDFW(const FSNode& file)
{
  return BSPF::endsWithIgnoreCase(file.getName(), ".mdfw");
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
int CartridgeMDFW::endCode()
{
  return ourEndCode;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
string CartridgeMDFW::endReason()
{
  const std::lock_guard<std::mutex> lock(ourEndLock);
  return ourEndReason;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartridgeMDFW::CartridgeMDFW(const FSNode& file, string_view md5,
                             const Settings& settings, uInt32 seed)
  : Cartridge(settings, md5),
    mySdDir{settings.getString("md.sd")},
    myOptions{settings.getString("md.option")},
    myImage{make_unique<uInt8[]>(IMAGE_SIZE)}
{
  const string& format = settings.getString("format");
  if(format != "PAL" && format != "NTSC")
    throw runtime_error("a .mdfw needs -format PAL or -format NTSC");

#ifdef BSPF_WINDOWS
  throw runtime_error("a .mdfw does not run on Windows itself: use WSL2");
#else
  myLibrary = dlopen(file.getPath().c_str(), RTLD_NOW | RTLD_LOCAL);
  if(!myLibrary)
    throw runtime_error(string{"not a .mdfw this computer can load: "} + dlerror());

  const auto entry = reinterpret_cast<emumd2600_plugin_entry_t>(
      dlsym(myLibrary, EMUMD2600_PLUGIN_ENTRY));
  string wrong;
  if(!entry)
    wrong = "not an Atari 2600 .mdfw (one for the ST is for EmuMD)";
  else if(myPlugin = entry(); !myPlugin || myPlugin->abi != EMUMD2600_PLUGIN_ABI)
    wrong = "the .mdfw has version " +
      std::to_string(myPlugin ? myPlugin->abi : 0) + " of the interface, and this Stella " +
      std::to_string(EMUMD2600_PLUGIN_ABI) + ": build it again with this emuMD2600";
  if(!wrong.empty())
  {
    dlclose(myLibrary);
    throw runtime_error(wrong);
  }
#endif

  myHost.abi      = EMUMD2600_PLUGIN_ABI;
  myHost.sd_dir   = mySdDir.empty() ? nullptr : mySdDir.c_str();
  myHost.options  = myOptions.c_str();
  myHost.verbose  = settings.getBool("md.verbose") ? 1 : 0;
  myHost.clock_hz = format == "PAL" ? 1182298 : 1193182;
  myHost.seed     = seed != 0 ? seed : 1;
  myHost.log      = boardLog;
  myHost.end_run  = boardEndRun;

  createRomAccessArrays(IMAGE_SIZE);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
CartridgeMDFW::~CartridgeMDFW()
{
  powerOff();
#ifndef BSPF_WINDOWS
  if(myLibrary)
    dlclose(myLibrary);
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeMDFW::powerOff()
{
  if(myPowered)
    myPlugin->power_off();
  myPowered = false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeMDFW::reset()
{
  powerOff();
  {
    const std::lock_guard<std::mutex> lock(ourEndLock);
    ourEndCode = 0;
    ourEndReason.clear();
  }
  // Stella has just set its count to 0
  myCycleOffset = myNextCycle;
  myPowered = myPlugin->power_on(&myHost, myNextCycle) == 0;
  if(!myPowered)
  {
    if(myNextCycle == 0)  // the console is being made
      throw runtime_error("the board could not start");
    boardEndRun(EMUMD2600_END_FAULT, "the board could not start again");
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void CartridgeMDFW::install(System& system)
{
  mySystem = &system;

  // Every access goes through the board
  for(uInt16 addr = 0x1000; addr < 0x2000; addr += System::PAGE_SIZE)
  {
    System::PageAccess access(this, System::PageAccessType::READ);
    access.romAccessBase = &myRomAccessBase[addr & 0xfff];
    access.romPeekCounter = &myRomAccessCounter[addr & 0xfff];
    access.romPokeCounter = &myRomAccessCounter[(addr & 0xfff) + IMAGE_SIZE];
    mySystem->setPageAccess(addr, access);
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt8 CartridgeMDFW::peek(uInt16 address)
{
  return mySystem->getDataBusState();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
emumd2600_answer_t CartridgeMDFW::bus(uInt16 address, uInt8 value, bool write)
{
  uInt64 cycle = myCycleOffset + mySystem->cycles();
  if(cycle < myNextCycle)  // the two reads of the reset vector
  {
    myCycleOffset += myNextCycle - cycle;
    cycle = myNextCycle;
  }
  myNextCycle = cycle + 1;

  const emumd2600_cycle_t c{cycle, static_cast<uInt16>(address & 0x1fff), value,
                            static_cast<uInt8>(write ? 1 : 0)};
  const emumd2600_answer_t answer = myPowered ? myPlugin->bus(&c) : emumd2600_answer_t{0, 0};

  // Not while the console is being made, where nothing would catch it: the
  // next cycle will
  if(ourEndCode != 0 && mySystem->cycles() != 0)
    throw FatalEmulationError("the board ended the run: " + endReason());
  return answer;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt8 CartridgeMDFW::overdrivePeek(uInt16 address, uInt8 value)
{
  const emumd2600_answer_t a = bus(address, value, false);
  return (value & ~a.drive) | (a.data & a.drive);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
uInt8 CartridgeMDFW::overdrivePoke(uInt16 address, uInt8 value)
{
  const emumd2600_answer_t a = bus(address, value, true);
  return value & (a.data | ~a.drive);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
const ByteBuffer& CartridgeMDFW::getImage(size_t& size) const
{
  size = IMAGE_SIZE;
  return myImage;
}
