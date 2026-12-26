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

#ifndef RUN_SCRIPT_HXX
#define RUN_SCRIPT_HXX

class Event;

#include "bspf.hxx"
#include "emumd2600_plugin.h"

/**
  What is pressed in a headless run, and when: a text file with one line for
  each change, in the order of their frames. A '#' starts a comment.

    FRAME p0 [up|down] [left|right] [fire]    what player 0 holds from there on
    FRAME p1 ...                              and player 1
    FRAME console [reset] [select]            the console's buttons
    FRAME tv color|bw                         its switches
    FRAME difficulty0 a|b                     (player 0's, on the left)
    FRAME difficulty1 a|b
    FRAME board [select] [up] [down]          a Multi-device's own buttons
    FRAME set NAME VALUE                      a variable of its firmware
    FRAME screenshot FILE                     saves that frame, once drawn
    FRAME report FILE                         and what happened up to its end

  The first frame is 0, and a change is there before its frame begins.
*/
class RunScript
{
  public:
    /**
      Read a script. Throws a runtime_error, with the line's number, for
      whatever cannot be done.

      @param file       The script; empty for none
      @param variables  The Multi-device firmware's, or null
    */
    RunScript(const string& file, const emumd2600_variable_t* variables);

    /**
      Make this frame's changes. To be called once for each frame, in order.
    */
    void apply(uInt32 frame, Event& event);

    /**
      Press again what the changes made so far hold.
    */
    void hold(Event& event) const;

    /**
      What to save after each frame.
    */
    struct Capture {
      uInt32 frame{0};
      bool report{false};  // or a picture
      string file;
    };
    const vector<Capture>& captures() const { return myCaptures; }

  private:
    struct Change {
      uInt32 frame{0};
      vector<std::pair<int, int>> events;  // Event::Type and its value
      const emumd2600_variable_t* variable{nullptr};
      uInt64 value{0};
      string file;         // what to save it in
      bool report{false};
    };
    vector<Change> myChanges;
    size_t myNext{0};
    vector<Capture> myCaptures;

  private:
    static Change parse(const string& line, const emumd2600_variable_t* variables);

    // Following constructors and assignment operators not supported
    RunScript() = delete;
    RunScript(const RunScript&) = delete;
    RunScript(RunScript&&) = delete;
    RunScript& operator=(const RunScript&) = delete;
    RunScript& operator=(RunScript&&) = delete;
};

#endif
