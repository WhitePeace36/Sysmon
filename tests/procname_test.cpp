// Tests for sys::processDisplayName (source/sys/procname.h).
//   cmake -S . -B build -DSYSMON_BUILD_TESTS=ON && cmake --build build && ctest --test-dir build
#include "sys/procname.h"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(const std::string& comm, const std::vector<std::string>& argv, const std::string& want,
           const std::string& cwd = std::string(), const std::map<std::string, std::string>& files = {},
           const std::string& exe = std::string())
{
    sys::NameContext ctx;
    ctx.cwd = [cwd] { return cwd; };
    ctx.exe = [exe] { return exe; };
    ctx.readFile = [files](const std::string& path, std::string& out) {
        const auto it = files.find(path);
        if (it == files.end())
            return false;
        out = it->second;
        return true;
    };
    const std::string got = sys::processDisplayName(comm, argv, ctx);
    if (got != want) {
        ++failures;
        std::string cmd;
        for (const std::string& a : argv)
            cmd += (cmd.empty() ? "" : " ") + a;
        std::printf("FAIL  [%s] %s\n      got  \"%s\"\n      want \"%s\"\n", comm.c_str(), cmd.c_str(), got.c_str(),
                    want.c_str());
    }
}

}  // namespace

int main()
{
    // Kernel threads and zombies have no command line: the kernel's name.
    check("kworker/0:1", {}, "kworker/0:1");
    // Plain programs: the binary's name.
    check("firefox", {"/usr/lib/firefox/firefox"}, "firefox");
    check("systemd", {"/sbin/init", "splash"}, "systemd", "", {}, "/usr/lib/systemd/systemd");
    // The program renamed its main thread: the binary, never the thread's name.
    check("GameThread", {"/home/u/Games/Foo/Binaries/Linux/FooGame-Linux-Shipping", "Foo"},
          "FooGame-Linux-Shipping", "", {}, "/home/u/Games/Foo/Binaries/Linux/FooGame-Linux-Shipping");
    check("GameThread", {"/home/u/Games/Foo/FooGame"}, "FooGame");  // exe not readable: argv[0]
    check("tokio-runtime-w", {"/usr/bin/my-daemon", "--serve"}, "my-daemon");
    check("tokio-runtime-w", {"my-daemon"}, "my-daemon", "", {}, "/opt/my/bin/my-daemon");
    check("9", {"sbx-telemetry-collector"}, "sbx-telemetry-collector", "", {}, "/memfd:sbx-telemetry-collector (deleted)");
    check("foo", {"/opt/foo/foo-bin"}, "foo-bin", "", {}, "/opt/foo/foo-bin");
    check("app", {"/usr/bin/app-launcher"}, "app-launcher", "", {}, "/usr/bin/app-launcher");
    check("Main", {"./launcher"}, "game.x86_64", "", {}, "/home/u/Games/Bar/game.x86_64 (deleted)");
    // Symlinks and multi-call binaries keep the name they were run by while comm still shows it.
    check("sh", {"/bin/sh", "-c", "x"}, "sh", "", {}, "/bin/busybox");  // an interpreter anyway
    check("ls", {"ls", "-l"}, "ls", "", {}, "/bin/busybox");
    check("vi", {"vi", "notes.txt"}, "vi", "", {}, "/usr/bin/vim.basic");
    // Process titles: the binary, else the title's program word.
    check("sshd-session", {"sshd-session: alice [priv]"}, "sshd-session");
    check("sshd-session", {"sshd: alice [priv]"}, "sshd-session");
    check("sshd", {"sshd: alice [priv]"}, "sshd", "", {}, "/usr/sbin/sshd");
    check("postgres", {"postgres: checkpointer "}, "postgres");
    check("nginx", {"nginx: worker process"}, "nginx", "", {}, "/usr/sbin/nginx");
    check("pool-1", {"nginx: worker process"}, "nginx");
    check("gunicorn", {"gunicorn: worker [app:server]"}, "gunicorn", "", {}, "/usr/bin/python3.12");
    // The whole command line rewritten into argv[0].
    check("worker", {"/usr/bin/foo-agent --config=/etc/foo/agent.conf"}, "foo-agent");
    check("worker", {"/opt/My App/app-bin -v"}, "app-bin");
    check("bash", {"-bash"}, "bash");
    check("(sd-pam)", {"(sd-pam)"}, "(sd-pam)");
    // Truncated comm, recovered from argv[0] as before.
    check("xdg-desktop-por", {"/usr/lib/xdg-desktop-portal-gtk"}, "xdg-desktop-portal-gtk");
    check("gsd-housekeepin", {"/usr/libexec/gsd-housekeeping"}, "gsd-housekeeping");

    // Python
    check("python3", {"/usr/bin/python3", "/usr/bin/blueman-applet"}, "blueman-applet");
    check("python3", {"python3", "-u", "train_model.py", "--epochs", "3"}, "train_model.py");
    check("python3", {"python3", "-m", "http.server", "8000"}, "http.server");
    check("python3.12", {"/usr/bin/python3.12", "-mpip", "install", "x"}, "pip");
    check("python3", {"python3", "-W", "ignore", "-X", "dev", "tool.py"}, "tool.py");
    check("python3", {"python3", "-c", "import time; time.sleep(9)"}, "python3");
    check("python3", {"python3", "-Ic", "print(1)"}, "python3");
    check("python3", {"python3"}, "python3");
    check("MainThread", {"/usr/bin/python3", "-c", "x"}, "python3");  // renamed thread: still the interpreter
    check("python3", {"python3", "/home/u/proj/src/main.py"}, "main.py (proj)");
    check("python", {"python", "manage.py", "runserver"}, "manage.py (mysite)", "/home/u/code/mysite");
    check("python3", {"python3", "main.py"}, "main.py");  // cwd unknown (another user's process)
    check("very_long_scrip", {"/usr/bin/python3", "/opt/x/very_long_script_name.py"}, "very_long_script_name.py");
    check("pypy3", {"pypy3", "bench.py"}, "bench.py");
    check("python3", {"/usr/bin/python3", "/home/u/Steam/steamapps/common/Proton 9.0/proton", "waitforexitandrun",
                      "Z:\\game.exe"},
          "proton");

    // Java
    check("java", {"java", "-Xmx4G", "-jar", "server.jar", "nogui"}, "server.jar (survival)", "/srv/minecraft/survival");
    check("java", {"java", "-jar", "/opt/tools/jd-gui-1.6.6.jar"}, "jd-gui-1.6.6.jar");
    check("java", {"/usr/lib/jvm/java-21-openjdk/bin/java", "-Xms64m", "-cp", "/x/gradle-launcher.jar",
                   "-Dfoo=bar", "org.gradle.launcher.daemon.bootstrap.GradleDaemon", "8.5"},
          "GradleDaemon");
    check("java", {"java", "-classpath", "a.jar:b.jar", "net.minecraft.client.main.Main", "--username", "x"},
          "Main (minecraft)");
    check("java", {"java", "--module-path", "mods", "-m", "com.example.app/com.example.app.Main"}, "Main (example)");
    check("java", {"java", "--module=org.jabref/org.jabref.Launcher"}, "Launcher (jabref)");
    check("java", {"java", "Hello.java"}, "Hello.java");
    check("java", {"java", "@user_jvm_args.txt", "@libraries/forge/unix_args.txt", "nogui"}, "BootstrapLauncher",
          "/srv/forge",
          {{"/srv/forge/user_jvm_args.txt", "# memory\n-Xmx8G\n"},
           {"/srv/forge/libraries/forge/unix_args.txt",
            "-p libraries/a.jar:libraries/b.jar\n--add-modules ALL-MODULE-PATH\n"
            "cpw.mods.bootstraplauncher.BootstrapLauncher\n--launchTarget forgeserver\n"}});
    check("java", {"java", "@args.txt"}, "java");  // argfile not readable

    // JavaScript
    check("node", {"node", "/usr/bin/npm", "run", "dev"}, "npm");
    check("node", {"node", "/home/u/web/node_modules/.bin/vite"}, "vite");
    check("node", {"node", "--inspect", "-r", "ts-node/register", "src/index.ts"}, "index.ts (web)", "/home/u/web");
    check("node", {"node", "-e", "setInterval(()=>{},1000)"}, "node");
    check("node", {"/usr/bin/node", "/usr/lib/node_modules/pnpm/bin/pnpm.cjs", "install"}, "pnpm.cjs");
    check("deno", {"deno", "run", "-A", "main.ts"}, "main.ts (bot)", "/home/u/bot");
    check("bun", {"bun", "run", "dev"}, "bun");
    check("bun", {"bun", "server.ts"}, "server.ts (api)", "/home/u/api");

    // Shells
    check("backup.sh", {"/bin/bash", "/home/u/bin/backup.sh", "--full"}, "backup.sh");
    check("bash", {"bash", "-e", "-o", "pipefail", "deploy.sh"}, "deploy.sh");
    check("sh", {"sh", "-c", "sleep 100"}, "sh");
    check("bash", {"bash", "-ec", "make"}, "bash");
    check("zsh", {"/usr/bin/zsh", "-i"}, "zsh");
    check("bash", {"bash", "-s", "arg"}, "bash");

    // Perl, Ruby, PHP, Lua, R
    check("perl", {"/usr/bin/perl", "-w", "/usr/bin/shutter"}, "shutter");
    check("perl", {"perl", "-ne", "print if /x/", "file.txt"}, "perl");
    check("perl", {"perl", "-I", "lib", "-MData::Dumper", "script.pl"}, "script.pl");
    check("ruby", {"ruby", "/usr/bin/bundle", "exec", "rails", "s"}, "bundle");
    check("ruby", {"ruby", "-e", "sleep"}, "ruby");
    check("php8.3", {"php8.3", "-d", "memory_limit=-1", "artisan", "queue:work"}, "artisan");
    check("php", {"php", "-f", "/var/www/cron.php"}, "cron.php");
    check("lua5.4", {"lua5.4", "-l", "socket", "bot.lua"}, "bot.lua");
    check("Rscript", {"/usr/bin/Rscript", "--vanilla", "analysis.R"}, "analysis.R");

    // .NET
    check("dotnet", {"dotnet", "exec", "--runtimeconfig", "x.json", "/opt/app/MyService.dll"}, "MyService.dll");
    check("dotnet", {"dotnet", "build"}, "dotnet");
    check("mono", {"mono", "--debug", "KeePass.exe"}, "KeePass.exe");

    // Wine and Proton
    check("GameThread", {"Z:\\home\\u\\Games\\Foo\\Binaries\\Win64\\Foo-Win64-Shipping.exe", "-dx12"},
          "Foo-Win64-Shipping.exe");
    check("Launcher.exe", {"C:\\Program Files\\Bar Studio\\Bar\\Launcher.exe"}, "Launcher.exe (Bar)");
    check("services.exe", {"C:\\windows\\system32\\services.exe"}, "services.exe");
    check("wine64-preload", {"/usr/bin/wine64-preloader", "/usr/bin/wine64", "setup.exe"}, "setup.exe");
    check("wine", {"wine", "winecfg"}, "winecfg");
    check("steam.exe", {"c:\\program files (x86)\\steam\\steam.exe", "-silent"}, "steam.exe");

    // Chromium, Electron, Firefox helpers
    check("chrome", {"/opt/google/chrome/chrome", "--type=renderer", "--crashpad-handler-pid=12"}, "chrome (renderer)");
    check("chrome", {"/opt/google/chrome/chrome --type=zygote --no-zygote-sandbox"}, "chrome (zygote)");
    check("chrome", {"/opt/google/chrome/chrome", "--type=utility", "--utility-sub-type=network.mojom.NetworkService"},
          "chrome (NetworkService)");
    check("steamwebhelper", {"./steamwebhelper", "--type=gpu-process"}, "steamwebhelper (gpu-process)");
    check("code", {"/usr/share/code/code", "--type=renderer"}, "code (renderer)");
    check("electron34", {"/usr/lib/electron34/electron", "/usr/lib/code/out/cli.js"}, "cli.js (code)");
    check("electron", {"electron", "/usr/lib/signal-desktop/resources/app.asar"}, "signal-desktop");
    check("electron", {"/usr/lib/electron/electron", "/usr/lib/obsidian/app.asar"}, "obsidian");
    check("electron", {"/usr/lib/electron/electron", "--type=renderer", "--app-path=/usr/lib/obsidian/app.asar"},
          "obsidian (renderer)");
    check("Isolated Web Co", {"/usr/lib/firefox/firefox", "-contentproc", "-childID", "5", "-isForBrowser",
                              "{8f1c}", "4212", "true", "tab"},
          "firefox (tab)");
    check("RDD Process", {"/usr/lib/firefox/firefox", "-contentproc", "{1a2b}", "4212", "true", "rdd"},
          "firefox (rdd)");
    // A program that only happens to take --type is not a browser helper unless it is the first argument.
    check("mount", {"mount", "/dev/sda1", "--type=ext4", "/mnt"}, "mount");

    if (failures) {
        std::printf("%d failed\n", failures);
        return 1;
    }
    std::printf("all passed\n");
    return 0;
}
