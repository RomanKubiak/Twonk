#include "Server.hpp"

#include "telepathy/Auth.hpp"

#include "json.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

/// @file Main.cpp
/// @brief The telepathy server's command line: run a session, or change who may join it.
///
///     telepathy serve [--config F]       run it
///     telepathy adduser NAME [--config F] add a user, or change their password
///     telepathy deluser NAME [--config F]
///
/// The config is JSON: listen, port, web (the stats page's port, 0 for none; port + 1 when left
/// out), storage, iterations and users. Only each password's derived
/// key is kept, never the password.

using nlohmann::json;
namespace fs = std::filesystem;

namespace {

const char* usage =
    "telepathy serve | adduser NAME [--password P] | deluser NAME   [--config FILE]\n";

/// @brief Reads a password without putting it on the screen.
std::string askPassword(const std::string& prompt)
{
    std::cout << prompt << std::flush;
    std::string line;
#ifdef _WIN32
    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(in, &mode);
    SetConsoleMode(in, mode & ~static_cast<DWORD>(ENABLE_ECHO_INPUT));
    std::getline(std::cin, line);
    SetConsoleMode(in, mode);
#else
    termios was{};
    tcgetattr(STDIN_FILENO, &was);
    termios now = was;
    now.c_lflag &= ~static_cast<tcflag_t>(ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &now);
    std::getline(std::cin, line);
    tcsetattr(STDIN_FILENO, TCSANOW, &was);
#endif
    std::cout << '\n';
    return line;
}

bool load(const fs::path& path, telepathy::Server::Config& out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const json j = json::parse(in, nullptr, false);
    if (!j.is_object()) return false;
    out.listen = j.value("listen", out.listen);
    out.port = j.value("port", out.port);
    if (j.contains("storage")) out.storage = fs::path(j.value("storage", std::string()));
    out.iterations = j.value("iterations", out.iterations);
    out.webPort = j.value("web", out.port == 0 ? 0 : out.port + 1);
    out.explain = j.value("explain", out.explain);
    if (j.contains("users") && j["users"].is_object())
        for (const auto& [name, entry] : j["users"].items())
            if (entry.is_object()) out.users[name] = entry.value("key", "");
    return true;
}

bool save(const fs::path& path, const telepathy::Server::Config& c)
{
    json users = json::object();
    for (const auto& [name, key] : c.users) users[name] = json{{"key", key}};
    const json j{{"listen", c.listen}, {"port", c.port}, {"storage", c.storage.string()},
                 {"iterations", c.iterations}, {"web", c.webPort}, {"explain", c.explain}, {"users", users}};
    const fs::path tmp = fs::path(path).concat(".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << j.dump(2) << '\n';
        if (!out) return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write, ec);   // the keys are in here
    return true;
}

}  // namespace

int main(int argc, char** argv)
{
    std::string command, who, given;
    bool wasGiven = false;
    fs::path configPath = "telepathy.json";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--config" && i + 1 < argc) configPath = argv[++i];
        else if (a == "--password" && i + 1 < argc) { given = argv[++i]; wasGiven = true; }
        else if (a == "-h" || a == "--help") { std::cout << usage; return 0; }
        else if (command.empty()) command = a;
        else if (who.empty()) who = a;
    }
    if (command.empty()) {
        std::cerr << usage;
        return 2;
    }

    telepathy::Server::Config config;
    config.storage = fs::path(configPath).parent_path() / "loops";
    const bool had = load(configPath, config);
    if (config.storage.empty()) config.storage = "loops";

    if (command == "adduser" || command == "deluser") {
        if (who.empty()) {
            std::cerr << usage;
            return 2;
        }
        if (command == "adduser") {
            // --password is for setting a session up from a script; without it, it is typed and
            // asked for twice, and never shown
            const std::string password = wasGiven ? given : askPassword("password for " + who + ": ");
            if (password.empty()) {
                std::cerr << "an empty password is not one\n";
                return 1;
            }
            if (!wasGiven && password != askPassword("again: ")) {
                std::cerr << "they do not match\n";
                return 1;
            }
            config.users[who] = telepathy::auth::deriveKey(password, who, config.iterations);
        } else {
            config.users.erase(who);
        }
        if (!save(configPath, config)) {
            std::cerr << "cannot write " << configPath.string() << '\n';
            return 1;
        }
        std::cout << (command == "adduser" ? "saved " : "removed ") << who << " in " << configPath.string() << '\n';
        return 0;
    }

    if (command != "serve") {
        std::cerr << usage;
        return 2;
    }
    if (!had) std::cerr << "note: no " << configPath.string() << " - going with the defaults\n";
    if (config.users.empty()) {
        std::cerr << "no users yet: telepathy adduser NAME --config " << configPath.string() << '\n';
        return 1;
    }

    try {
        asio::io_context io(1);
        telepathy::LoopStore store(config.storage);
        telepathy::Server server(io, config, store);
        asio::signal_set signals(io, SIGINT, SIGTERM);
        signals.async_wait([&io](const asio::error_code&, int) { io.stop(); });
        asio::co_spawn(io, [&server] { return server.accept(); }, asio::detached);
        asio::co_spawn(io, [&server] { return server.sample(); }, asio::detached);
        if (config.webPort != 0) asio::co_spawn(io, [&server] { return server.web(); }, asio::detached);
        io.run();
    } catch (const std::exception& e) {
        std::cerr << "stopped: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
