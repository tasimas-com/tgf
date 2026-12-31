// X11 has no file window of its own: the desktop's zenity or kdialog shows it.
#include "platform/x11/x11_common.h"

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <vector>

extern char** environ;

namespace tgf::platform {
namespace {

bool installed(const char* name) noexcept {
    const char* path = std::getenv("PATH");
    std::string all = path ? path : "/usr/bin:/bin";
    std::size_t start = 0;
    while (start <= all.size()) {
        std::size_t end = all.find(':', start);
        if (end == std::string::npos) end = all.size();
        const std::string file = all.substr(start, end - start) + "/" + name;
        if (access(file.c_str(), X_OK) == 0) return true;
        start = end + 1;
    }
    return false;
}

// Runs the program while the application keeps repainting.
int run(const std::vector<std::string>& args, std::string& output) noexcept {
    std::vector<char*> argv;
    for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    int pipes[2];
    if (pipe2(pipes, O_CLOEXEC) != 0) return -1;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipes[1], STDOUT_FILENO);
    pid_t child = 0;
    const int failed = posix_spawnp(&child, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipes[1]);
    if (failed) {
        close(pipes[0]);
        return -1;
    }
    fcntl(pipes[0], F_SETFL, O_NONBLOCK);
    for (;;) {
        char buffer[4096];
        const ssize_t n = read(pipes[0], buffer, sizeof(buffer));
        if (n > 0) {
            output.append(buffer, static_cast<std::size_t>(n));
        } else if (n == 0) {
            break; // the program closed its output
        } else if (errno == EAGAIN || errno == EINTR) {
            x11::sleep_until_event(100, pipes[0]);
            x11::pump();
        } else {
            break;
        }
    }
    close(pipes[0]);
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

} // namespace

bool file_dialog(const FileDialog& desc, PathCallback callback, void* user) noexcept {
    const std::string title = x11::to_utf8(desc.title);
    const std::string name = x11::to_utf8(desc.filter_name);
    std::string patterns = x11::to_utf8(desc.filter_pattern); // "*.png;*.jpg"
    for (char& c : patterns)
        if (c == ';') c = ' ';
    const bool multiple = desc.multiple && !desc.save;

    std::vector<std::string> args;
    if (installed("zenity")) {
        args = {"zenity", "--file-selection"};
        if (desc.save) args.insert(args.end(), {"--save", "--confirm-overwrite"});
        if (multiple) args.insert(args.end(), {"--multiple", "--separator=\n"});
        if (!title.empty()) args.push_back("--title=" + title);
        if (!patterns.empty()) args.push_back("--file-filter=" + name + " | " + patterns);
    } else if (installed("kdialog")) {
        args = {"kdialog"};
        if (!title.empty()) args.insert(args.end(), {"--title", title});
        if (multiple) args.insert(args.end(), {"--multiple", "--separate-output"});
        args.push_back(desc.save ? "--getsavefilename" : "--getopenfilename");
        args.push_back(".");
        if (!patterns.empty()) args.push_back(name + " (" + patterns + ")");
    } else {
        TGF_REPORT(FileDialogMissing, "neither zenity nor kdialog is installed");
        return false;
    }

    const auto owner = desc.owner ? static_cast<::Window>(reinterpret_cast<std::uintptr_t>(
                                        desc.owner->native_handle()))
                                  : 0;
    if (owner) x11::block_window(owner, true);
    std::string output;
    const int code = run(args, output);
    if (owner) x11::block_window(owner, false);
    if (code == 1) return false; // cancelled: not an error
    if (code != 0) {
        TGF_REPORT(FileDialogFailed, "%s ended with code %d", args[0].c_str(), code);
        return false;
    }
    bool any = false;
    std::size_t start = 0;
    while (start < output.size()) {
        std::size_t end = output.find('\n', start);
        if (end == std::string::npos) end = output.size();
        const std::string path = output.substr(start, end - start);
        start = end + 1;
        if (path.empty()) continue;
        any = true;
        if (callback) callback(path.c_str(), user);
    }
    return any;
}

} // namespace tgf::platform
