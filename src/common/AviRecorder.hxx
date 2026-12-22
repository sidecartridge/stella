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

#ifndef AVI_RECORDER_HXX
#define AVI_RECORDER_HXX

class FBSurface;

#include <fstream>

#include "bspf.hxx"
#include "audio/HighPass.hxx"
#include "Rect.hxx"

/**
  A film of a run: an AVI file with every frame as a PNG, and the TIA's sound
  as it made it, in stereo with 16 bits.

  The file has one length for all its frames, so it is the average of the
  sound made in each: picture and sound end together, whatever number of
  scanlines the program draws.
*/
class AviRecorder
{
  public:
    /**
      Start a file. Throws a runtime_error if it cannot be written.
    */
    explicit AviRecorder(const string& file);
    ~AviRecorder();

    /**
      Where the TIA adds its samples, left and right in turn. Not while a
      frame is being added.
    */
    vector<Int16>& samples() { return mySamples; }

    /**
      Add a frame, with the samples made since the last one. Throws a
      runtime_error if it cannot be written.

      @param surface  The picture
      @param rect     The part of the surface that has it
      @param count    How many frames it was on the screen for
      @param rate     Samples a second
    */
    void frame(const FBSurface& surface, const Common::Rect& rect, uInt32 count,
               uInt32 rate);

    /**
      End the file, or remove it if it has no frame. Without this, a player
      finds no length or index in it.
      Throws a runtime_error if it cannot be written.
    */
    void finish();

  private:
    void header();
    void end(const char* why);
    void endChunk(const char* name, size_t from);
    void check() const;

  private:
    struct Chunk { const char* name; uInt32 at, size; };

    string myFile;
    std::ofstream myOut;
    bool myOpen{true};
    vector<Int16> mySamples;
    vector<Chunk> myChunks;
    uInt32 myWidth{0}, myHeight{0}, myRate{0};
    uInt32 myFrames{0};
    uInt64 mySampleCount{0};
    unique_ptr<HighPass> myLeft, myRight;

  private:
    // Following constructors and assignment operators not supported
    AviRecorder() = delete;
    AviRecorder(const AviRecorder&) = delete;
    AviRecorder(AviRecorder&&) = delete;
    AviRecorder& operator=(const AviRecorder&) = delete;
    AviRecorder& operator=(AviRecorder&&) = delete;
};

#endif
