// The name the Details tab shows for a process.
//
// The kernel's name (comm) is cut to 15 characters and is the interpreter for
// scripts ("python3", "java", "node", "bash"), the Windows thread name for
// Wine/Proton games ("GameThread") and one of Chromium's or Firefox's many
// identical helpers. The command line usually says more: the script, jar,
// main class or module, the .exe, the Electron app, the helper's role.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace sys {

struct NameContext {
    // Working directory of the process, for relative paths ("python main.py").
    // Empty if unknown, e.g. for other users' processes.
    std::function<std::string()> cwd;
    // Target of /proc/<pid>/exe. Empty if unknown (again: other users' processes).
    std::function<std::string()> exe;
    // Reads a small file, for Java's @argfiles. False if it cannot be read.
    std::function<bool(const std::string& path, std::string& out)> readFile;
};

// comm: the name in /proc/<pid>/stat. argv: /proc/<pid>/cmdline split at the
// NULs (empty for kernel threads and zombies). Falls back to comm whenever
// the command line gives nothing better.
//
//   python3 -m http.server       -> http.server
//   python3 /opt/tool/main.py    -> main.py (tool)
//   java -jar server.jar         -> server.jar (<directory it runs in>)
//   java -cp ... org.gradle...GradleDaemon -> GradleDaemon
//   node /usr/bin/npm run dev    -> npm
//   electron /usr/lib/code/out/cli.js -> cli.js (code)
//   Z:\games\Foo\Foo-Win64-Shipping.exe -> Foo-Win64-Shipping.exe
//   chrome --type=renderer ...   -> chrome (renderer)
std::string processDisplayName(const std::string& comm, const std::vector<std::string>& argv,
                               const NameContext& ctx = {});

}  // namespace sys
