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

#ifndef BUS_TRACE_HXX
#define BUS_TRACE_HXX

class System;
class TIA;
class Cartridge;

#include <bitset>
#include <fstream>

#include "bspf.hxx"

/**
  What the 6507 does on its bus in a headless run: a text file with one line
  for each access, in order. Those that start with '#' are not accesses: the
  first two name the format and its fields, '# reset' is the console's reset,
  and the last one counts the accesses, so a file that was cut shows it.

    cycle frame line clock kind addr value pc bank

  'kind' is op (an instruction's first byte), arg (its others), read, dummy (a
  read that the 6507 does not use) or write. The first four numbers are decimal,
  and the beam's place is that of the cycle's end; addr, value and pc are hex.
  'value' is the 6507's in a write, whatever a cartridge makes of it. 'bank' is
  the cartridge's after a read, and before a write. A read that ended the run has "--" for value.
*/
class BusTrace
{
  public:
    enum class Kind: uInt8 { op, arg, read, dummy, write };

    /**
      Throws a runtime_error if the file cannot be written, and an
      invalid_argument if 'at' cannot be read.

      @param file       The trace
      @param at         Addresses and ranges, as "1FF8-1FFF,19", by A0-A12;
                        empty for all
      @param system     For the cycle
      @param tia        For the beam's place
      @param cart       For its banks, or null if it has none to tell
    */
    BusTrace(const string& file, string_view at, const System& system, const TIA& tia, const Cartridge* cart);

    /**
      Note the cycle and the beam's place, before the access: a write can end
      the frame.
    */
    void beam();

    /**
      A read, after its beam(), with -1 for a value that never came.
    */
    void read(Kind kind, uInt16 addr, int value, uInt16 pc)
    {
      if(myWanted[addr & 0x1FFF]) line(kind, addr, value, pc);
    }

    /**
      A write that is about to be made.
    */
    void write(uInt16 addr, uInt8 value, uInt16 pc)
    {
      if(myWanted[addr & 0x1FFF]) { beam(); line(Kind::write, addr, value, pc); }
    }

    /**
      The two reads of a reset, which no instruction makes.
    */
    void reset(uInt16 pc);

    void setFrame(uInt32 frame) { myFrame = frame; }

    /**
      Whether all of it could be written so far.
    */
    bool good() const { return myOut.good(); }

    /**
      Write the last line. Answers whether the file is whole.
    */
    bool finish();

  private:
    // -1 for a value or a pc that there is not
    void line(Kind kind, uInt16 addr, int value, int pc);

  private:
    std::ofstream myOut;
    std::bitset<0x2000> myWanted;
    const System& mySystem;
    const TIA& myTIA;
    const Cartridge* myCart{nullptr};
    uInt32 myFrame{0}, myFrameNow{0};
    uInt64 myCycle{0};
    uInt32 myScanline{0}, myClock{0};
    uInt64 myCount{0};

  private:
    // Following constructors and assignment operators not supported
    BusTrace() = delete;
    BusTrace(const BusTrace&) = delete;
    BusTrace(BusTrace&&) = delete;
    BusTrace& operator=(const BusTrace&) = delete;
    BusTrace& operator=(BusTrace&&) = delete;
};

#endif
