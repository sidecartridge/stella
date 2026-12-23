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

#include <charconv>
#include <stdexcept>

#include "Cart.hxx"
#include "System.hxx"
#include "TIA.hxx"
#include "BusTrace.hxx"

namespace {
  // An address of up to four hex digits
  uInt16 address(string_view text, string_view all)
  {
    uInt16 value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
    if(text.empty() || error != std::errc{} || end != text.data() + text.size())
      throw std::invalid_argument("the trace's addresses, as in 1FF8-1FFF,19: not '" + string{all} + "'");
    return value;
  }
}  // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
BusTrace::BusTrace(const string& file, string_view at, const System& system, const TIA& tia,
                   const Cartridge* cart)
  : mySystem{system},
    myTIA{tia},
    myCart{cart}
{
  if(at.empty())
    myWanted.set();
  for(size_t from = 0; !at.empty() && from <= at.size();)
  {
    const size_t comma = std::min(at.find(',', from), at.size());
    const string_view part = at.substr(from, comma - from);
    const size_t dash = part.find('-');
    const uInt16 first = address(part.substr(0, dash), at),
      last = dash == string_view::npos ? first : address(part.substr(dash + 1), at);
    if(last < first)
      throw std::invalid_argument("the trace's addresses: '" + string{part} + "' goes backwards");
    for(uInt32 i = first; i <= last; ++i)
      myWanted.set(i & 0x1FFF);
    from = comma + 1;
  }

  myOut.open(file, std::ios_base::binary | std::ios_base::trunc);
  myOut << "# emumd2600 trace 1\n# cycle frame line clock kind addr value pc bank\n";
  myOut.flush();
  if(!myOut)
    throw runtime_error("could not write the trace: " + file);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void BusTrace::beam()
{
  myCycle = mySystem.cycles();
  myTIA.beamNow(myScanline, myClock);
  // A write can end the frame before its instruction's last cycle
  myFrameNow = myFrame + (myTIA.newFramePending() ? 1 : 0);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void BusTrace::line(Kind kind, uInt16 addr, int value, int pc)
{
  static constexpr std::array<string_view, 5> kinds = {"op", "arg", "read", "dummy", "write"};
  std::array<char, 100> text;
  char *p = text.data(), *const end = p + text.size();
  const auto number = [&](uInt64 n) { p = std::to_chars(p, end, n).ptr; *p++ = ' '; };
  const auto hex = [&](int n, int digits) {
    while(digits--) *p++ = n < 0 ? '-' : "0123456789ABCDEF"[(n >> (4 * digits)) & 15];
    *p++ = ' ';
  };

  number(myCycle);
  number(myFrameNow);
  number(myScanline);
  number(myClock);
  p = std::copy_n(kinds[static_cast<int>(kind)].data(), kinds[static_cast<int>(kind)].size(), p);
  *p++ = ' ';
  hex(addr, 4);
  hex(value, 2);
  hex(pc, pc < 0 ? 1 : 4);
  if(myCart && (addr & 0x1000)) number(myCart->getBank(addr));
  else { *p++ = '-'; ++p; }
  p[-1] = '\n';
  myOut.write(text.data(), p - text.data());
  ++myCount;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void BusTrace::reset(uInt16 pc)
{
  beam();
  myOut << "# reset\n";
  for(const int i: {0, 1})
    if(myWanted[0x1FFC + i])
      line(Kind::read, static_cast<uInt16>(0xFFFC + i), (pc >> (8 * i)) & 0xFF, -1);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool BusTrace::finish()
{
  myOut << "# end " << myCount << '\n';
  myOut.close();
  return !myOut.fail();
}
