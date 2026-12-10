#include "procname.h"

#include <cctype>
#include <set>

namespace sys {

namespace {

using Strings = std::vector<std::string>;

std::string lower(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool startsWith(const std::string& s, const std::string& prefix)
{
    return s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWithCi(const std::string& s, const std::string& suffix)
{
    return s.size() >= suffix.size() && lower(s.substr(s.size() - suffix.size())) == suffix;
}

// File names, class names and directories that say little on their own.
const std::set<std::string> kGeneric{
    "main",  "__main__", "index",  "app",      "application", "cli",      "server",  "client",
    "run",   "start",    "starter", "launch",  "launcher",    "bootstrap", "boot",   "entry",
    "entrypoint", "program", "runner", "init", "setup",       "manage",   "wrapper",
};

// Directories that never name the program: skipped when looking for one that does.
const std::set<std::string> kPlainDirs{
    "bin",      "sbin",    "src",     "source",  "lib",           "lib32",         "lib64",
    "libexec",  "share",   "usr",     "local",   "opt",           "dist",          "build",
    "out",      "target",  "scripts", "script",  "resources",     "node_modules",  ".bin",
    "js",       "python",  "site-packages", "dist-packages", "release", "debug", "binaries",
    "win64",    "win32",   "x64",     "x86",     "home",          "tmp",           "app.asar",
};

// A Windows path (Wine and Proton put the Windows command line into argv).
bool isWindowsPath(const std::string& s)
{
    if (s.size() >= 3 && std::isalpha(static_cast<unsigned char>(s[0])) && s[1] == ':' && (s[2] == '\\' || s[2] == '/'))
        return true;
    return s.find('\\') != std::string::npos || endsWithCi(s, ".exe");
}

bool isAbsolute(const std::string& s, bool windows)
{
    if (s.empty())
        return false;
    if (s[0] == '/')
        return true;
    return windows && (s[0] == '\\' || (s.size() >= 2 && s[1] == ':'));
}

// Components of a path, with "." and ".." resolved.
Strings pathParts(const std::string& path, bool windows)
{
    Strings parts;
    std::string cur;
    auto push = [&] {
        if (cur == "..") {
            if (!parts.empty())
                parts.pop_back();
        } else if (!cur.empty() && cur != ".") {
            parts.push_back(cur);
        }
        cur.clear();
    };
    for (char c : path) {
        if (c == '/' || (windows && c == '\\'))
            push();
        else
            cur += c;
    }
    push();
    return parts;
}

std::string unixBase(const std::string& path)
{
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string stem(const std::string& file)
{
    const size_t dot = file.rfind('.');
    return dot == std::string::npos || dot == 0 ? file : file.substr(0, dot);
}

bool isPlainDir(const std::string& dir)
{
    const std::string d = lower(dir);
    return kPlainDirs.count(d) || kGeneric.count(d) || d.find(':') != std::string::npos;
}

// "name.py", or "main.py (project)" when the file name alone says nothing.
std::string fileLabel(const std::string& path, bool windows, const NameContext& ctx)
{
    Strings parts = pathParts(path, windows);
    if (parts.empty())
        return std::string();
    const std::string file = parts.back();
    if (!kGeneric.count(lower(stem(file))))
        return file;
    if (!isAbsolute(path, windows) && ctx.cwd) {
        const std::string cwd = ctx.cwd();
        if (!cwd.empty())
            parts = pathParts(cwd + "/" + path, windows);
    }
    for (size_t i = parts.size() - 1; i-- > 0;) {
        if (!isPlainDir(parts[i]))
            return file + " (" + parts[i] + ")";
    }
    return file;
}

// A Java main class: "GradleDaemon" for org.gradle...GradleDaemon,
// "Main (minecraft)" for net.minecraft.client.main.Main.
std::string classLabel(const std::string& cls)
{
    Strings parts;
    size_t start = 0;
    for (size_t dot; (dot = cls.find('.', start)) != std::string::npos; start = dot + 1)
        parts.push_back(cls.substr(start, dot - start));
    parts.push_back(cls.substr(start));
    const std::string& simple = parts.back();
    if (simple.empty() || !kGeneric.count(lower(simple)))
        return simple.empty() ? cls : simple;
    for (size_t i = parts.size() - 1; i-- > 1;) {  // parts[0] is the domain (com, org, net, ...)
        if (!isPlainDir(parts[i]))
            return simple + " (" + parts[i] + ")";
    }
    return simple;
}

// An Electron app directory or archive: /usr/lib/signal-desktop/resources/app.asar -> signal-desktop.
std::string electronAppLabel(const std::string& path, const NameContext& ctx)
{
    if (endsWithCi(path, ".js") || endsWithCi(path, ".cjs") || endsWithCi(path, ".mjs"))
        return fileLabel(path, false, ctx);
    const Strings parts = pathParts(path, false);
    for (size_t i = parts.size(); i-- > 0;) {
        if (isPlainDir(parts[i]) || lower(parts[i]) == "default_app.asar")
            continue;
        return endsWithCi(parts[i], ".asar") ? stem(parts[i]) : parts[i];
    }
    return std::string();
}

// Java @argfiles: arguments separated by white space, quotes allowed, # comments.
Strings splitArgFile(const std::string& text)
{
    Strings out;
    std::string cur;
    bool have = false;
    char quote = 0;
    for (size_t k = 0; k < text.size(); ++k) {
        const char c = text[k];
        if (quote) {
            if (c == quote)
                quote = 0;
            else if (c == '\\' && k + 1 < text.size())
                cur += text[++k];
            else
                cur += c;
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
            have = true;
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            if (have)
                out.push_back(cur);
            cur.clear();
            have = false;
        } else if (c == '#' && !have) {
            while (k + 1 < text.size() && text[k + 1] != '\n')
                ++k;
        } else {
            cur += c;
            have = true;
        }
    }
    if (have)
        out.push_back(cur);
    return out;
}

// ------------------------------------------------------------ interpreters --

enum class Kind { None, Python, Java, Node, DenoBun, Shell, Perl, Ruby, Php, Lua, R, Dotnet, Mono, Wine, Electron };

struct Spec {
    std::set<std::string> withArg;    // options that take the next argument (unless written --opt=value)
    std::set<std::string> code;       // the program is on the command line: no better name than the interpreter
    std::set<std::string> module;     // the argument names a module or class
    std::set<std::string> file;       // the argument is the program file
    std::set<std::string> skipWords;  // subcommands before the program file (deno run, dotnet exec)
    std::set<std::string> exts;       // if set, the program file must have one of these extensions
    // Clustered short options (python -uc, perl -ne, bash -ec): letters that
    // take an argument (rest of the word, else the next one), letters that
    // take the rest of the word only, letters that mean code / a module follows.
    std::string shortArg, shortJoined, shortCode, shortModule;
    bool plusOptions = false;      // shells: +o name
    bool fileMustLookLikeFile = false;  // deno/bun: "bun run dev" runs a package.json script
};

const Spec& specFor(Kind kind)
{
    static const Spec none;
    static const Spec python{{"--check-hash-based-pycs"}, {"-c"}, {"-m"}, {}, {}, {}, "WX", "", "c", "m"};
    static const Spec java{{"-cp", "-classpath", "--class-path", "-p", "--module-path", "--upgrade-module-path",
                            "--add-modules", "--limit-modules", "--add-reads", "--add-exports", "--add-opens",
                            "--patch-module", "--source", "--enable-native-access"},
                           {},
                           {"-m", "--module"},
                           {"-jar"},
                           {}, {}, "", "", "", ""};
    static const Spec node{{"-r", "--require", "--import", "--loader", "--experimental-loader", "-C", "--conditions"},
                           {"-e", "--eval", "-p", "--print", "--run", "-i", "--interactive"},
                           {}, {}, {}, {}, "", "", "", ""};
    static Spec denoBun = [] {
        Spec s = node;
        s.skipWords = {"run"};
        s.fileMustLookLikeFile = true;
        return s;
    }();
    static Spec shell = [] {
        Spec s{{"-o", "+o", "-O", "+O", "--rcfile", "--init-file"}, {"-c"}, {}, {}, {}, {}, "oO", "", "cs", ""};
        s.plusOptions = true;
        return s;
    }();
    static const Spec perl{{}, {"-e", "-E"}, {}, {}, {}, {}, "I", "MmCdDxil0", "eE", ""};
    static const Spec ruby{{}, {"-e"}, {}, {}, {}, {}, "IrC", "EFiKTWx0", "e", ""};
    static const Spec php{{"-c", "-d", "-z", "-t", "-S"}, {"-r", "-a"}, {}, {"-f"}, {}, {}, "", "", "", ""};
    static const Spec lua{{"-l"}, {"-e", "-i"}, {}, {}, {}, {}, "", "", "", ""};
    static const Spec r{{}, {"-e"}, {}, {}, {}, {}, "", "", "", ""};
    static const Spec dotnet{{"--runtimeconfig", "--depsfile", "--additionalprobingpath", "--additional-deps",
                              "--fx-version", "--roll-forward", "--roll-forward-on-no-candidate-fx"},
                             {}, {}, {}, {"exec"}, {".dll", ".exe"}, "", "", "", ""};
    static const Spec mono{{}, {}, {}, {}, {}, {".exe", ".dll"}, "", "", "", ""};
    switch (kind) {
    case Kind::Python: return python;
    case Kind::Java: return java;
    case Kind::Node: return node;
    case Kind::DenoBun: return denoBun;
    case Kind::Shell: return shell;
    case Kind::Perl: return perl;
    case Kind::Ruby: return ruby;
    case Kind::Php: return php;
    case Kind::Lua: return lua;
    case Kind::R: return r;
    case Kind::Dotnet: return dotnet;
    case Kind::Mono: return mono;
    default: return none;
    }
}

// "python3.12" -> "python", "electron34" -> "electron", "wine64" -> "wine".
std::string stripVersion(std::string s)
{
    while (!s.empty() && (std::isdigit(static_cast<unsigned char>(s.back())) || s.back() == '.' || s.back() == '-' ||
                          s.back() == '_'))
        s.pop_back();
    return s;
}

Kind kindOf(const std::string& base)
{
    const std::string n = lower(base);
    const std::string s = stripVersion(n);
    if (s == "python" || s == "pypy")
        return Kind::Python;
    if (s == "java" || s == "javaw")
        return Kind::Java;
    if (s == "node" || s == "nodejs")
        return Kind::Node;
    if (s == "deno" || s == "bun")
        return Kind::DenoBun;
    if (s == "sh" || s == "bash" || s == "dash" || s == "zsh" || s == "ksh" || s == "mksh" || s == "ash" ||
        s == "fish")
        return Kind::Shell;
    if (s == "perl")
        return Kind::Perl;
    if (s == "ruby")
        return Kind::Ruby;
    if (s == "php")
        return Kind::Php;
    if (s == "lua" || s == "luajit")
        return Kind::Lua;
    if (s == "rscript")
        return Kind::R;
    if (s == "dotnet")
        return Kind::Dotnet;
    if (s == "mono" || s == "mono-sgen")
        return Kind::Mono;
    if (s == "wine" || s == "wineloader" || (startsWith(n, "wine") && endsWithCi(n, "preloader")))
        return Kind::Wine;
    if (s == "electron")
        return Kind::Electron;
    return Kind::None;
}

std::string moduleLabel(Kind kind, const std::string& m)
{
    if (kind == Kind::Java) {
        const size_t slash = m.find('/');  // module/main.Class
        return slash == std::string::npos ? m : classLabel(m.substr(slash + 1));
    }
    return m;
}

// What an interpreter runs; empty when the command line does not say.
std::string interpretedName(Kind kind, const Strings& argv, const NameContext& ctx)
{
    Strings a(argv.begin() + 1, argv.end());

    if (kind == Kind::Electron) {
        for (const std::string& arg : a) {
            if (startsWith(arg, "--app-path="))
                return electronAppLabel(arg.substr(11), ctx);
        }
        for (const std::string& arg : a) {
            if (!arg.empty() && arg[0] != '-')
                return electronAppLabel(arg, ctx);
        }
        return std::string();
    }
    if (kind == Kind::Wine) {
        for (const std::string& arg : a) {
            if (arg.empty() || arg[0] == '-' || kindOf(unixBase(arg)) == Kind::Wine)
                continue;
            return fileLabel(arg, true, ctx);
        }
        return std::string();
    }

    const Spec& spec = specFor(kind);
    std::string target;
    bool skipped = false;
    int argFiles = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        const std::string arg = a[i];
        if (arg.empty())
            continue;
        if (kind == Kind::Java && arg[0] == '@' && arg.size() > 1 && arg[1] != '@') {
            std::string path = arg.substr(1), text;
            if (path[0] != '/') {
                const std::string cwd = ctx.cwd ? ctx.cwd() : std::string();
                path = cwd.empty() ? std::string() : cwd + "/" + path;
            }
            if (++argFiles <= 8 && !path.empty() && ctx.readFile && ctx.readFile(path, text)) {
                const Strings more = splitArgFile(text);
                a.insert(a.begin() + static_cast<std::ptrdiff_t>(i) + 1, more.begin(), more.end());
            }
            continue;
        }
        if (arg == "--") {
            if (i + 1 < a.size())
                target = a[i + 1];
            break;
        }
        const bool option = arg.size() > 1 && (arg[0] == '-' || (spec.plusOptions && arg[0] == '+'));
        if (!option) {
            if (!skipped && spec.skipWords.count(arg)) {
                skipped = true;
                continue;
            }
            target = arg;
            break;
        }

        std::string key = arg, value;
        bool inlineValue = false;
        const size_t eq = arg.find('=');
        if (startsWith(arg, "--") && eq != std::string::npos) {
            key = arg.substr(0, eq);
            value = arg.substr(eq + 1);
            inlineValue = true;
        }
        auto next = [&]() -> std::string {
            if (inlineValue)
                return value;
            return i + 1 < a.size() ? a[++i] : std::string();
        };
        if (spec.code.count(key))
            return std::string();
        if (spec.module.count(key)) {
            const std::string m = next();
            return m.empty() ? std::string() : moduleLabel(kind, m);
        }
        if (spec.file.count(key)) {
            target = next();
            break;
        }
        if (spec.withArg.count(key)) {
            if (!inlineValue)
                ++i;
            continue;
        }
        if (arg[1] == '-')
            continue;
        for (size_t j = 1; j < arg.size(); ++j) {  // clustered short options
            const char ch = arg[j];
            const std::string rest = arg.substr(j + 1);
            if (spec.shortCode.find(ch) != std::string::npos)
                return std::string();
            if (spec.shortModule.find(ch) != std::string::npos) {
                const std::string m = !rest.empty() ? rest : (i + 1 < a.size() ? a[++i] : std::string());
                return m.empty() ? std::string() : moduleLabel(kind, m);
            }
            if (spec.shortArg.find(ch) != std::string::npos) {
                if (rest.empty())
                    ++i;
                break;
            }
            if (spec.shortJoined.find(ch) != std::string::npos)
                break;
        }
    }

    if (target.empty() || target == "-")
        return std::string();
    if (spec.fileMustLookLikeFile && target.find_first_of("/.") == std::string::npos)
        return std::string();
    if (!spec.exts.empty()) {
        bool ok = false;
        for (const std::string& ext : spec.exts)
            ok = ok || endsWithCi(target, ext);
        if (!ok)
            return std::string();
    }
    if (kind == Kind::Java && target.find('/') == std::string::npos && !endsWithCi(target, ".jar") &&
        !endsWithCi(target, ".java"))
        return classLabel(target);
    return fileLabel(target, isWindowsPath(target), ctx);
}

// The role of a browser helper process: Chromium/Electron "--type=renderer",
// Firefox "-contentproc ... tab".
std::string roleOf(const Strings& argv)
{
    if (argv.size() < 2)
        return std::string();
    if (startsWith(argv[1], "--type=")) {
        std::string role = argv[1].substr(7);
        for (size_t i = 2; i < argv.size(); ++i) {
            if (startsWith(argv[i], "--utility-sub-type=")) {  // network.mojom.NetworkService
                const std::string sub = argv[i].substr(19);
                const size_t dot = sub.rfind('.');
                if (!sub.empty())
                    role = dot == std::string::npos ? sub : sub.substr(dot + 1);
                break;
            }
        }
        return role;
    }
    if (argv[1] == "-contentproc" && argv.size() > 2) {
        const std::string& last = argv.back();
        bool word = !last.empty() && last.size() <= 16;
        for (char c : last)
            word = word && std::islower(static_cast<unsigned char>(c));
        return word ? last : std::string();
    }
    return std::string();
}

// File name of the executable: "/usr/bin/foo (deleted)" -> foo, "/memfd:foo (deleted)" -> foo.
std::string exeName(const NameContext& ctx)
{
    std::string exe = ctx.exe ? ctx.exe() : std::string();
    const std::string deleted = " (deleted)";
    if (exe.size() > deleted.size() && exe.compare(exe.size() - deleted.size(), deleted.size(), deleted) == 0)
        exe.resize(exe.size() - deleted.size());
    exe = unixBase(exe);
    if (startsWith(exe, "memfd:"))
        exe.erase(0, 6);
    return exe;
}

Strings splitSpaces(const std::string& s)
{
    Strings out;
    size_t start = 0;
    while (start < s.size()) {
        const size_t end = s.find(' ', start);
        const size_t stop = end == std::string::npos ? s.size() : end;
        if (stop > start)
            out.push_back(s.substr(start, stop - start));
        start = stop + 1;
    }
    return out;
}

// The name of the binary a process runs, never the name of its main thread:
// programs rename that thread at will ("GameThread", "tokio-runtime-w",
// "Web Content"), and comm then no longer says what runs.
//
// base is argv[0]'s file name. /proc/<pid>/exe is the binary itself, but it
// is only readable for our own processes, and it names the target of a
// symlink: busybox for "sh", vim for "vi". So argv[0] stays when the kernel's
// name shows the process still goes by it (comm is set from the executed
// file's name at exec, cut to 15 characters); otherwise the binary wins, and
// argv[0] stands in for it when it cannot be read.
std::string binaryName(const std::string& base, const std::string& comm, const NameContext& ctx)
{
    const bool notRenamed = comm == base || (comm.size() >= 15 && startsWith(base, comm));
    if (notRenamed)
        return base;
    const std::string exe = exeName(ctx);
    return exe.empty() ? base : exe;
}

// See the title case in processDisplayName.
std::string titleName(const std::string& title, const std::string& comm, const NameContext& ctx)
{
    const std::string exe = exeName(ctx);
    if (!exe.empty() && kindOf(exe) == Kind::None)
        return exe;
    std::string word = title.substr(0, title.find(' '));
    while (!word.empty() && (word.back() == ':' || word.back() == ','))
        word.pop_back();
    word = unixBase(word);
    if (word.empty())
        return exe.empty() ? comm : exe;
    // The kernel's name is the executed file's: keep it where it is the longer
    // form of the title's word ("sshd-session" for "sshd: alice").
    if (comm.size() > word.size() && startsWith(comm, word) && comm.size() < 15)
        return comm;
    return word;
}

}  // namespace

std::string processDisplayName(const std::string& comm, const Strings& argvIn, const NameContext& ctx)
{
    if (argvIn.empty() || argvIn[0].empty())
        return comm;

    Strings argv = argvIn;
    // Chromium's zygote children write their whole command line into argv[0].
    if (argv.size() == 1 && argv[0][0] == '/' && argv[0].find(' ') != std::string::npos && !comm.empty() &&
        startsWith(unixBase(argv[0].substr(0, argv[0].find(' '))), comm))
        argv = splitSpaces(argv[0]);
    // Other programs that do the same: the path ends where the first option starts
    // ("/usr/bin/foo --config=/etc/x", "/opt/My App/app -v").
    if (argv.size() == 1 && (argv[0][0] == '/' || argv[0][0] == '.')) {
        const size_t opt = argv[0].find(" -");
        if (opt != std::string::npos) {
            Strings split{argv[0].substr(0, opt)};
            for (const std::string& a : splitSpaces(argv[0].substr(opt + 1)))
                split.push_back(a);
            argv = split;
        }
    }

    std::string argv0 = argv[0];
    if (argv0[0] == '-')  // login shells: "-bash"
        argv0.erase(0, argv0.find_first_not_of('-'));
    if (argv0.empty())
        return comm;

    // A title the program set for itself ("sshd: alice [priv]", "postgres: checkpointer",
    // "nginx: worker process"): the binary if /proc/<pid>/exe says, else the
    // title's first word.
    if (argv0.find(' ') != std::string::npos && argv0[0] != '/' && argv0[0] != '.' && !isWindowsPath(argv0))
        return titleName(argv0, comm, ctx);

    if (isWindowsPath(argv0)) {
        const std::string label = fileLabel(argv0, true, ctx);
        if (!label.empty())
            return label;
    }

    const std::string base = unixBase(argv0);
    const Kind kind = kindOf(base);
    std::string name;
    if (kind != Kind::None)
        name = interpretedName(kind, argv, ctx);
    const std::string role = kind == Kind::None || kind == Kind::Electron ? roleOf(argv) : std::string();
    if (name.empty()) {
        if (kind != Kind::None || !role.empty())
            name = base;  // the interpreter itself; every browser helper under the browser's name
        else
            name = binaryName(base, comm, ctx);
    }
    if (!role.empty())
        name += " (" + role + ")";
    return name;
}

}  // namespace sys
