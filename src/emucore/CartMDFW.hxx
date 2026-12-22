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

#ifndef CARTRIDGE_MDFW_HXX
#define CARTRIDGE_MDFW_HXX

class System;

#include "bspf.hxx"
#include "Cart.hxx"
#include "FSNode.hxx"
#include "emumd2600_plugin.h"

/**
  An Atari 2600 Multi-device: a cartridge that is a board with a program of
  its own, built for this computer as a shared library (a .mdfw, made by
  emuMD2600's mdfw). The library is asked for its answer on every bus cycle
  of the 6507, whatever the address; emumd2600_plugin.h has the details.
*/
class CartridgeMDFW : public Cartridge
{
  public:
    /**
      Load the board's library.

      @param file      The .mdfw
      @param md5       An identifier for the cartridge
      @param settings  Its 'format' has to be PAL or NTSC: finding it by
                       running the console first would run the board too
      @param seed      Of the board's random numbers
    */
    CartridgeMDFW(const FSNode& file, string_view md5, const Settings& settings,
                  uInt32 seed);
    ~CartridgeMDFW() override;

    static bool isMDFW(const FSNode& file);

    /**
      Why the board ended the run: 0 if it did not.
    */
    static int endCode();
    static string endReason();

    /**
      The firmware's variables, ended by one with no name; may be null.
    */
    const emumd2600_variable_t* variables() const { return myPlugin->variables; }

    void reset() override;
    void install(System& system) override;

    // The board's state is not ours to save
    bool save(Serializer& out) const override { return false; }
    bool load(Serializer& in) override { return false; }

    // The answer is given in overdrivePeek and overdrivePoke, which only the
    // 6507's own cycles reach; anything else that reads sees the last value
    uInt8 peek(uInt16 address) override;
    bool poke(uInt16 address, uInt8 value) override { return false; }
    uInt8 overdrivePeek(uInt16 address, uInt8 value) override;
    uInt8 overdrivePoke(uInt16 address, uInt8 value) override;
    bool doesBusStuffing() override { return true; }

    bool patch(uInt16 address, uInt8 value) override { return false; }
    const ByteBuffer& getImage(size_t& size) const override;
    string name() const override { return "CartridgeMDFW"; }

  private:
    emumd2600_answer_t bus(uInt16 address, uInt8 value, bool write);
    void powerOff();

  private:
    System* mySystem{nullptr};
    void* myLibrary{nullptr};
    const emumd2600_plugin_t* myPlugin{nullptr};
    emumd2600_host_t myHost{};
    string mySdDir, myOptions;
    bool myPowered{false};

    // Stella's count starts again at a reset, which also reads the reset
    // vector with no cycle counted: the board's own never stops
    uInt64 myNextCycle{0}, myCycleOffset{0};

    // Nothing to show in the debugger: an empty ROM
    ByteBuffer myImage;

  private:
    // Following constructors and assignment operators not supported
    CartridgeMDFW() = delete;
    CartridgeMDFW(const CartridgeMDFW&) = delete;
    CartridgeMDFW(CartridgeMDFW&&) = delete;
    CartridgeMDFW& operator=(const CartridgeMDFW&) = delete;
    CartridgeMDFW& operator=(CartridgeMDFW&&) = delete;
};

#endif
