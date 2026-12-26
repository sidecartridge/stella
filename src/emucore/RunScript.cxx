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

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "Event.hxx"
#include "RunScript.hxx"

namespace {
  // The variable of emuMD2600's runtime with the board's buttons held
  constexpr const char* BUTTONS = "mdfw.buttons";

  using Names = vector<std::pair<string, int>>;

  const Names STICK[2] = {
    { {"up", Event::LeftJoystickUp}, {"down", Event::LeftJoystickDown},
      {"left", Event::LeftJoystickLeft}, {"right", Event::LeftJoystickRight},
      {"fire", Event::LeftJoystickFire} },
    { {"up", Event::RightJoystickUp}, {"down", Event::RightJoystickDown},
      {"left", Event::RightJoystickLeft}, {"right", Event::RightJoystickRight},
      {"fire", Event::RightJoystickFire} }
  };
  const Names CONSOLE = { {"reset", Event::ConsoleReset}, {"select", Event::ConsoleSelect} };
  const Names TV = { {"color", Event::ConsoleColor}, {"bw", Event::ConsoleBlackWhite} };
  const Names DIFFICULTY[2] = {
    { {"a", Event::ConsoleLeftDiffA}, {"b", Event::ConsoleLeftDiffB} },
    { {"a", Event::ConsoleRightDiffA}, {"b", Event::ConsoleRightDiffB} }
  };
  const Names BOARD = { {"select", 1}, {"up", 2}, {"down", 4} };

  // A whole number of 64 bits at most, 0x1F or 31; one below 0 has its sign
  bool number(const string& text, uInt64& value, bool& negative)
  {
    negative = text.starts_with('-');
    const string digits = text.substr(negative ? 1 : 0);
    if(digits.empty() || !std::isdigit(static_cast<unsigned char>(digits[0])))
      return false;
    const bool hex = digits.starts_with("0x") || digits.starts_with("0X");
    size_t used = 0;
    try {
      value = std::stoull(digits, &used, hex ? 16 : 10);
    }
    catch(const std::exception&) {
      return false;
    }
    return used == digits.size();
  }

  // The words of a line, each one of these names and only once
  vector<bool> chosen(const vector<string>& words, const Names& names)
  {
    vector<bool> on(names.size());
    for(const auto& word: words)
    {
      const auto it = std::find_if(names.begin(), names.end(),
          [&word](const auto& n) { return n.first == word; });
      if(it == names.end())
        throw runtime_error("'" + word + "' is not something to press or set here");
      if(on[it - names.begin()])
        throw runtime_error("'" + word + "' is there twice");
      on[it - names.begin()] = true;
    }
    return on;
  }

  const emumd2600_variable_t* find(const emumd2600_variable_t* v, const string& name)
  {
    for(; v && v->name; ++v)
      if(name == v->name)
        return v;
    return nullptr;
  }
}  // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
RunScript::RunScript(const string& file, const emumd2600_variable_t* variables)
{
  if(file.empty())
    return;

  // Some systems open a folder, as a file with nothing in it
  std::error_code none;
  std::ifstream in(file);
  if(!in || std::filesystem::is_directory(file, none))
    throw runtime_error("cannot read the script: " + file);

  string line;
  for(int n = 1; std::getline(in, line); ++n)
  {
    line.resize(std::min(line.size(), line.find('#')));
    if(line.find_first_not_of(" \t\r") == string::npos)
      continue;
    try
    {
      const Change change = parse(line, variables);
      if(!myChanges.empty() && change.frame < myChanges.back().frame)
        throw runtime_error("its frame is before the last line's");
      myChanges.push_back(change);
      for(const auto& c: myCaptures)
        if(c.file == change.file)
          throw runtime_error("'" + c.file + "' is another frame's already");
      if(!change.file.empty())
        myCaptures.push_back({change.frame, change.report, change.file});
    }
    catch(const runtime_error& e)
    {
      throw runtime_error(file + ":" + std::to_string(n) + ": " + e.what());
    }
  }
  if(in.bad())
    throw runtime_error("cannot read the script: " + file);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
RunScript::Change RunScript::parse(const string& line,
                                   const emumd2600_variable_t* variables)
{
  std::istringstream in(line);
  string frame, what;
  vector<string> words;
  in >> frame >> what;
  for(string word; in >> word; )
    words.push_back(word);

  Change change;
  uInt64 value = 0;
  bool negative = false;
  if(!number(frame, value, negative) || negative || value > 0xffffffffU)
    throw runtime_error("'" + frame + "' is not a frame's number");
  change.frame = static_cast<uInt32>(value);

  const auto hold = [&](const Names& names) {
    const vector<bool> on = chosen(words, names);
    for(size_t i = 0; i < names.size(); ++i)
      change.events.emplace_back(names[i].second, on[i] ? 1 : 0);
    return on;
  };

  if(what == "p0" || what == "p1")
  {
    const vector<bool> on = hold(STICK[what == "p1"]);
    if((on[0] && on[1]) || (on[2] && on[3]))
      throw runtime_error("a joystick cannot go both ways");
  }
  else if(what == "console")
    hold(CONSOLE);
  else if(what == "tv" || what == "difficulty0" || what == "difficulty1")
  {
    if(words.size() != 1)
      throw runtime_error("'" + what + "' takes one word");
    hold(what == "tv" ? TV : DIFFICULTY[what == "difficulty1"]);
  }
  else if(what == "board")
  {
    change.variable = find(variables, BUTTONS);
    if(!change.variable)
      throw runtime_error("only a .mdfw of emuMD2600 has the board's buttons");
    const vector<bool> on = chosen(words, BOARD);
    for(size_t i = 0; i < BOARD.size(); ++i)
      change.value |= on[i] ? BOARD[i].second : 0;
  }
  else if(what == "screenshot" || what == "report")
  {
    // The rest of the line, spaces and all
    if(words.empty())
      throw runtime_error("'" + what + "' takes a file");
    const size_t from = line.find_first_not_of(" \t", line.find(what) + what.size());
    change.file = line.substr(from, line.find_last_not_of(" \t\r") + 1 - from);
    change.report = what == "report";
  }
  else if(what == "set")
  {
    // The last word is the value: a name may have spaces, as "a[1 + 2]"
    if(words.size() < 2)
      throw runtime_error("'set' takes a variable's name and its value");
    const string text = words.back();
    // As it is written in the line, spaces and all
    size_t from = line.find("set") + 3, to = line.find_last_not_of(" \t\r") + 1 - text.size();
    from = line.find_first_not_of(" \t", from);
    to = line.find_last_not_of(" \t", to - 1) + 1;
    const string name = line.substr(from, to - from);
    change.variable = find(variables, name);
    if(!change.variable)
      throw runtime_error("no variable '" + name + "' in mdfw.ini's [variables]");
    const uInt32 size = change.variable->size;
    if(size != 1 && size != 2 && size != 4 && size != 8)
      throw runtime_error("'" + name + "' is not a number");
    if(!number(text, value, negative))
      throw runtime_error("'" + text + "' is not a whole number");
    const uInt32 bits = size * 8;
    if(negative ? value > (1ULL << (bits - 1)) : bits < 64 && (value >> bits) != 0)
      throw runtime_error("'" + text + "' does not fit in '" + name + "'");
    change.value = negative ? 0 - value : value;
  }
  else
    throw runtime_error("'" + what + "' is not p0, p1, console, tv, difficulty0, "
                        "difficulty1, board, set, screenshot or report");
  return change;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void RunScript::apply(uInt32 frame, Event& event)
{
  for(; myNext < myChanges.size() && myChanges[myNext].frame <= frame; ++myNext)
  {
    const Change& change = myChanges[myNext];
    for(const auto& [type, value]: change.events)
      event.set(static_cast<Event::Type>(type), value);
    if(change.variable)
    {
      void* at = const_cast<void*>(change.variable->at);
      const auto write = [&](auto n) { std::memcpy(at, &n, sizeof(n)); };
      switch(change.variable->size)
      {
        case 1:  write(static_cast<uInt8>(change.value));   break;
        case 2:  write(static_cast<uInt16>(change.value));  break;
        case 4:  write(static_cast<uInt32>(change.value));  break;
        default: write(change.value);                       break;
      }
    }
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void RunScript::hold(Event& event) const
{
  for(size_t i = 0; i < myNext; ++i)
    for(const auto& [type, value]: myChanges[i].events)
      event.set(static_cast<Event::Type>(type), value);
}
