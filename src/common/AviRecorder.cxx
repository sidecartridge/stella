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

#include <cmath>
#include <cstdio>

#include "FBSurface.hxx"
#ifdef IMAGE_SUPPORT
  #include "PNGLibrary.hxx"
#endif
#include "AviRecorder.hxx"

namespace {
  // From "RIFF" to the first frame
  constexpr uInt32 HEADER_SIZE = 326;
  // Where "movi" is: the index counts from there
  constexpr uInt32 MOVI = HEADER_SIZE - 4;
  // Some players read the sizes as signed
  constexpr uInt32 MAX_SIZE = 0x7f000000;
  // As in Stella's own sound: the TIA's has no values below 0
  constexpr float HIGH_PASS_CUT_OFF = 10;

  // Little-endian, whatever the computer
  void put(string& s, uInt32 value, int bytes = 4)
  {
    for(int i = 0; i < bytes; ++i)
      s += static_cast<char>(value >> (8 * i));
  }
}  // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
AviRecorder::AviRecorder(const string& file)
  : myFile{file},
    myOut{file, std::ios_base::binary | std::ios_base::trunc}
{
#ifndef IMAGE_SUPPORT
  throw runtime_error("this Stella was built without PNG support");
#endif
  header();
  check();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
AviRecorder::~AviRecorder()
{
  try { finish(); }
  catch(const runtime_error& e) { cerr << e.what() << '\n'; }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void AviRecorder::check() const
{
  if(!myOut)
    throw runtime_error("could not write the recording: " + myFile);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void AviRecorder::endChunk(const char* name, size_t from)
{
  const size_t end = myOut.tellp();
  const auto size = static_cast<uInt32>(end - from);
  string s;
  put(s, size);
  myOut.seekp(from - 4);
  myOut << s;
  myOut.seekp(end);
  if(size & 1)
    myOut.put(0);
  myChunks.push_back({name, static_cast<uInt32>(from - 8 - MOVI), size});
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void AviRecorder::frame(const FBSurface& surface, const Common::Rect& rect,
                        uInt32 count, uInt32 rate)
{
  if(!myOpen)
  {
    mySamples.clear();
    return;
  }
  if(myFrames == 0)
  {
    myWidth = rect.w();
    myHeight = rect.h();
    myRate = rate;
    myLeft = make_unique<HighPass>(HIGH_PASS_CUT_OFF, static_cast<float>(rate));
    myRight = make_unique<HighPass>(HIGH_PASS_CUT_OFF, static_cast<float>(rate));
  }
  else if(rect.w() != myWidth || rect.h() != myHeight || rate != myRate)
  {
    end("the picture or the sound has another size");
    return;
  }

  for(uInt32 i = 0; i < count; ++i)
  {
    myOut << "00dc" << string(4, '\0');
    const size_t from = myOut.tellp();
  #ifdef IMAGE_SUPPORT
    PNGLibrary::saveImage(myOut, surface, rect, VariantList{}, true);
  #endif
    endChunk("00dc", from);
    ++myFrames;
  }

  string sound;
  sound.reserve(mySamples.size() * 2);
  for(size_t i = 0; i + 1 < mySamples.size(); i += 2)
  {
    const auto add = [&sound](HighPass& filter, Int16 sample) {
      const float value = std::round(filter.apply(sample));
      put(sound, static_cast<uInt32>(static_cast<Int32>(
          BSPF::clamp(value, -32768.F, 32767.F))), 2);
    };
    add(*myLeft, mySamples[i]);
    add(*myRight, mySamples[i + 1]);
  }
  mySampleCount += mySamples.size() / 2;
  mySamples.clear();
  myOut << "01wb" << string(4, '\0');
  const size_t from = myOut.tellp();
  myOut << sound;
  endChunk("01wb", from);
  if(!myOut)
    myOpen = false;  // nothing more can be done with it
  check();

  // With room for the index
  if(static_cast<size_t>(myOut.tellp()) + myChunks.size() * 16 > MAX_SIZE)
    end("it has the 2 GB that an AVI can have");
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void AviRecorder::end(const char* why)
{
  cerr << "the recording ends here, as " << why << ": " << myFile << '\n';
  finish();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void AviRecorder::finish()
{
  if(!myOpen)
    return;
  myOpen = false;
  if(myFrames == 0)
  {
    // The run did not start: there is no film
    myOut.close();
    std::remove(myFile.c_str());
    return;
  }

  string index{"idx1"};
  put(index, static_cast<uInt32>(myChunks.size() * 16));
  for(const auto& chunk: myChunks)
  {
    index += chunk.name;
    put(index, 0x10);  // a frame that needs no other
    put(index, chunk.at);
    put(index, chunk.size);
  }
  const auto end = static_cast<uInt32>(myOut.tellp());
  myOut << index;
  const auto size = static_cast<uInt32>(myOut.tellp());
  myOut.seekp(0);
  header();
  string s;
  put(s, size - 8);
  myOut.seekp(4);
  myOut << s;
  s.clear();
  put(s, end - MOVI);
  myOut.seekp(MOVI - 4);
  myOut << s;
  myOut.close();
  check();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void AviRecorder::header()
{
  const uInt32 rate = myRate ? myRate : 1;
  const auto usPerFrame = myFrames && mySampleCount
    ? static_cast<uInt32>(std::llround(1e6 * static_cast<double>(mySampleCount) / rate / myFrames))
    : 20000U;
  const auto samples = static_cast<uInt32>(mySampleCount);

  string s{"RIFF"};
  put(s, 0);
  s += "AVI LIST";
  put(s, 294);
  s += "hdrlavih";
  put(s, 56);
  put(s, usPerFrame);
  put(s, 0);
  put(s, 0);
  put(s, 0x110);  // it has an index, and its frames are in turns
  put(s, myFrames);
  put(s, 0);
  put(s, 2);  // streams
  put(s, 0);
  put(s, myWidth);
  put(s, myHeight);
  s += string(16, '\0');

  s += "LIST";
  put(s, 116);
  s += "strlstrh";
  put(s, 56);
  s += "vidsMPNG";
  s += string(12, '\0');
  put(s, usPerFrame);
  put(s, 1000000);
  put(s, 0);
  put(s, myFrames);
  put(s, 0);
  put(s, 0xffffffff);
  put(s, 0);
  put(s, 0);
  put(s, myWidth, 2);
  put(s, myHeight, 2);
  s += "strf";
  put(s, 40);
  put(s, 40);
  put(s, myWidth);
  put(s, myHeight);
  put(s, 1, 2);
  put(s, 24, 2);
  s += "MPNG";
  put(s, myWidth * myHeight * 3);
  s += string(16, '\0');

  s += "LIST";
  put(s, 94);
  s += "strlstrh";
  put(s, 56);
  s += "auds";
  s += string(16, '\0');
  put(s, 4);
  put(s, rate * 4);
  put(s, 0);
  put(s, samples);
  put(s, 0);
  put(s, 0xffffffff);
  put(s, 4);
  s += string(8, '\0');
  s += "strf";
  put(s, 18);
  put(s, 1, 2);  // PCM
  put(s, 2, 2);
  put(s, rate);
  put(s, rate * 4);
  put(s, 4, 2);
  put(s, 16, 2);
  put(s, 0, 2);

  s += "LIST";
  put(s, 4);
  s += "movi";
  if(s.size() != HEADER_SIZE)
    throw runtime_error("the recording's header has " + std::to_string(s.size()) + " bytes");
  myOut << s;
}
