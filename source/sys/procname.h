// The name the Details tab shows for a process.
//
// The kernel's name (comm) is really the main thread's name: cut to 15
// characters, whatever the program renamed that thread to ("GameThread",
// "tokio-runtime-w"), the interpreter for scripts ("python3", "java", "node",
// "bash") and one of Chromium's or Firefox's many identical helpers. The command line usually says more: the script, jar,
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
// NULs (empty for kernel threads and zombies, which keep comm). Otherwise the
// name is the binary's (from ctx.exe, else argv[0]), never comm when the
// program renamed its main thread; for interpreters, what they run.
//
//   python3 -m http.server       -> http.server
//   python3 /opt/tool/main.py    -> main.py (tool)
//   java -jar server.jar         -> server.jar (<directory it runs in>)
//   java -cp ... org.gradle...GradleDaemon -> GradleDaemon
//   node /usr/bin/npm run dev    -> npm
//   electron /usr/lib/code/out/cli.js -> cli.js (code)
//   Z:\games\Foo\Foo-Win64-Shipping.exe -> Foo-Win64-Shipping.exe
//   chrome --type=renderer ...   -> chrome (renderer)
//   /opt/foo/foo-game, comm "GameThread" -> foo-game
std::string processDisplayName(const std::string& comm, const std::vector<std::string>& argv,
                               const NameContext& ctx = {});

}  // namespace sys
