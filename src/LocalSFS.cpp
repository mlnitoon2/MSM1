#include "game/LocalSFS.h"
#include "game/LocalBalance.h"
#include <chrono>
#include <algorithm>
#include <array>
#include <fstream>
#include <random>
#include <stdexcept>
#include <thread>
#include <utility>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace network {
    namespace {
        using namespace sfs;
#ifdef _WIN32
        using Handle = SOCKET;
        constexpr Handle invalid = INVALID_SOCKET;
        using SockLength = int;

        struct SocketLibrary {
            SocketLibrary() {
                WSADATA data{};
                if (WSAStartup(MAKEWORD(2, 2), &data))
                    throw std::runtime_error("Cannot initialize sockets");
            }

            ~SocketLibrary() {
                WSACleanup();
            }
        };
#else
        using Handle = int;
        constexpr Handle invalid = -1;
        using SockLength = socklen_t;

        struct SocketLibrary {};
#endif
        struct Socket {
            Handle value = invalid;

            explicit Socket(Handle fd = invalid) : value(fd) {}

            ~Socket() {
                close();
            }

            Socket(const Socket&) = delete;
            Socket& operator=(const Socket&) = delete;

            Socket(Socket&& other) noexcept : value(std::exchange(other.value, invalid)) {}

            Socket& operator=(Socket&& other) noexcept {
                if (this != &other) {
                    close();
                    value = std::exchange(other.value, invalid);
                }
                return *this;
            }

            void close() {
                if (value == invalid)
                    return;
#ifdef _WIN32
                closesocket(value);
#else
                ::close(value);
#endif
                value = invalid;
            }

            void stop() {
                if (value != invalid) {
#ifdef _WIN32
                    shutdown(value, SD_BOTH);
#else
                    shutdown(value, SHUT_RDWR);
#endif
                }
            }
        };

        Socket tcp() {
            Socket s(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
            if (s.value == invalid)
                throw std::runtime_error("Cannot create local SFS socket");
            return s;
        }

        void timeout(Socket& s) {
#ifdef _WIN32
            DWORD limit = 3000;
#else
            timeval limit{3, 0};
#endif
            if (setsockopt(s.value, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&limit),
                           sizeof(limit)) ||
                setsockopt(s.value, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&limit),
                           sizeof(limit)))
                throw std::runtime_error("Cannot set local SFS timeout");
        }

        void readExact(Socket& socket, uint8_t* bytes, size_t count) {
            while (count) {
                auto n =
                    recv(socket.value, reinterpret_cast<char*>(bytes), static_cast<int>(count), 0);
                if (n <= 0)
                    throw std::runtime_error("Local SFS connection closed");
                count -= size_t(n);
                bytes += n;
            }
        }

        Message receive(Socket& socket) {
            Bytes bytes(3);
            readExact(socket, bytes.data(), 3);
            if (bytes[0] & 8) {
                bytes.resize(5);
                readExact(socket, bytes.data() + 3, 2);
            }
            size_t length = 0;
            for (size_t i = 1; i < bytes.size(); ++i)
                length = (length << 8) | bytes[i];
            if (length == 0 || length > 1024 * 1024)
                throw std::runtime_error("Invalid local SFS packet size");
            auto header = bytes.size();
            bytes.resize(header + length);
            readExact(socket, bytes.data() + header, length);
            return decodePacket(bytes);
        }

        void transmit(Socket& socket, const Message& message) {
            const auto data = encodePacket(message);
            size_t pos = 0;
            while (pos < data.size()) {
#ifdef MSG_NOSIGNAL
                constexpr int flags = MSG_NOSIGNAL;
#else
                constexpr int flags = 0;
#endif
                auto n = send(socket.value, reinterpret_cast<const char*>(data.data() + pos),
                              static_cast<int>(data.size() - pos), flags);
                if (n <= 0)
                    throw std::runtime_error("Local SFS write failed");
                pos += size_t(n);
            }
        }

        std::string challenge() {
            std::random_device random;
            std::string value;
            const char* hex = "0123456789abcdef";
            for (int i = 0; i < 32; ++i)
                value += hex[random() & 15];
            return value;
        }

        SFSObjectWrapper error(const std::string& reason) {
            SFSObjectWrapper p;
            p.put("ok", false);
            p.put("message", reason);
            return p;
        }

        struct Monster {
            int32_t id, x, y;
            std::string type;
            int32_t level = 1, feeds = 0;
            int64_t collected = 0;
            bool muted = false;
        };

        struct World {
            std::filesystem::path path;
            std::set<std::string> catalog;
            std::vector<Monster> monsters;
            SFSObjectWrapper libraries;
            std::set<std::pair<int, int>> placement;
            int32_t nextId = 1;
            int32_t coins = game::localBalance::startingCoins,
                    diamonds = game::localBalance::startingDiamonds,
                    food = game::localBalance::startingFood, xp = 0, eggId = 0;
            std::string egg;
            int64_t laid = 0, hatches = 0;

            static int64_t now() {
                return std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                    .count();
            }

            int32_t monsterId(const std::string& type) const {
                auto list = libraries.getSFSArray("monsters_data");
                if (list)
                    for (const auto& v : list->values) {
                        auto row = std::get<std::shared_ptr<SFSObjectWrapper>>(v);
                        if (row->getString("genes") == type)
                            return row->getInt("monster_id");
                    }
                int id = 0;
                for (char c : type)
                    if (c >= 'A' && c <= 'E')
                        id |= 1 << (c - 'A');
                return id;
            }

            std::string fromId(int id) const {
                for (const auto& type : catalog)
                    if (monsterId(type) == id)
                        return type;
                return {};
            }

            int32_t accrued(const Monster& m) const {
                auto seconds = std::clamp<int64_t>(now() - m.collected, 0, 86400);
                return int32_t(
                    std::min<int64_t>(game::localBalance::coinCapacity(m.level),
                                      seconds * game::localBalance::coinRate(m.level) / 60));
            }

            World(std::filesystem::path file, std::set<std::string> allowed, SFSObjectWrapper db,
                  std::set<std::pair<int, int>> cells)
                : path(std::move(file)), catalog(std::move(allowed)), libraries(std::move(db)),
                  placement(std::move(cells)) {
                if (!std::filesystem::exists(path))
                    return;
                if (std::filesystem::file_size(path) > 1024 * 1024)
                    throw std::runtime_error("Invalid local world save size");
                std::ifstream in(path, std::ios::binary);
                Bytes data((std::istreambuf_iterator<char>(in)), {});
                auto object = decodeObject(data);
                coins = object.getInt("coins", coins);
                diamonds = object.getInt("diamonds", diamonds);
                food = object.getInt("food", food);
                xp = object.getInt("xp", 0);
                nextId = std::clamp(object.getInt("next_id", 1), 1, 1000000);
                if (auto e = object.getSFSObj("nursery")) {
                    egg = e->getString("type");
                    eggId = e->getInt("user_egg_id");
                    laid = e->getLong("laid_on");
                    hatches = e->getLong("hatches_on");
                    if (!catalog.count(egg) || eggId < 1 || laid < 0 || hatches < laid)
                        throw std::runtime_error("Invalid saved nursery");
                    nextId = std::max(nextId, eggId + 1);
                }
                auto list = object.getSFSArray("monsters");
                if (!list || list->size() > 32)
                    throw std::runtime_error("Invalid local world save");
                std::set<int32_t> ids;
                for (const auto& item : list->values) {
                    auto ptr = std::get_if<std::shared_ptr<SFSObjectWrapper>>(&item);
                    if (!ptr || !*ptr)
                        throw std::runtime_error("Invalid local monster");
                    const auto& p = **ptr;
                    Monster m{p.getInt("user_monster_id", -1), p.getInt("pos_x", -1),
                              p.getInt("pos_y", -1), p.getString("type")};
                    if (m.id < 1 || m.id > 1000000 || !ids.insert(m.id).second ||
                        !catalog.count(m.type))
                        throw std::runtime_error("Invalid local monster data");
                    // Migrate old preview positions to the closest available original tile.
                    if (!valid(m.x, m.y, -1) && !placement.empty()) {
                        int best = INT32_MAX;
                        std::pair<int, int> chosen{};
                        for (const auto& cell : placement)
                            if (valid(cell.first, cell.second, -1)) {
                                int dx = cell.first - m.x, dy = cell.second - m.y;
                                int distance = dx * dx + dy * dy;
                                if (distance < best) {
                                    best = distance;
                                    chosen = cell;
                                }
                            }
                        if (best == INT32_MAX)
                            throw std::runtime_error("No free tile for saved monster");
                        m.x = chosen.first;
                        m.y = chosen.second;
                    }
                    if (!valid(m.x, m.y, -1))
                        throw std::runtime_error("Invalid local monster position");
                    m.level = std::clamp(p.getInt("level", 1), 1, 15);
                    m.feeds = std::clamp(p.getInt("feeds", 0), 0, 3);
                    m.collected = p.getLong("collected_on", now());
                    m.muted = p.getBool("muted");
                    monsters.push_back(m);
                    nextId = std::max(nextId, m.id + 1);
                }
            }

            bool valid(int32_t x, int32_t y, int32_t ignore) const {
                if (placement.empty()) {
                    if (x < 30 || x > 610 || y < 60 || y > 285)
                        return false;
                } else if (!placement.count({x, y}))
                    return false;
                for (const auto& m : monsters)
                    if (m.id != ignore && (x - m.x) * (x - m.x) + (y - m.y) * (y - m.y) < 20 * 20)
                        return false;
                return true;
            }

            SFSObjectWrapper state() const {
                SFSObjectWrapper p;
                p.put("ok", true);
                p.put("user_id", int32_t(1));
                p.put("bbb_id", "1");
                p.put("island_id", int32_t(1));
                p.put("coins", coins);
                p.put("diamonds", diamonds);
                p.put("food", food);
                p.put("xp", xp);
                p.put("level", int32_t(1 + xp / 100));
                p.put("next_id", nextId);
                p.put("server_time", now());
                if (!egg.empty()) {
                    auto e = std::make_shared<SFSObjectWrapper>();
                    e->put("type", egg);
                    e->put("monster_id", monsterId(egg));
                    e->put("user_egg_id", eggId);
                    e->put("laid_on", laid);
                    e->put("hatches_on", hatches);
                    p.put("nursery", e);
                }
                auto list = std::make_shared<SFSArrayWrapper>();
                for (const auto& m : monsters) {
                    auto item = std::make_shared<SFSObjectWrapper>();
                    item->put("user_monster_id", m.id);
                    item->put("type", m.type);
                    item->put("pos_x", m.x);
                    item->put("pos_y", m.y);
                    item->put("monster_id", monsterId(m.type));
                    item->put("level", m.level);
                    item->put("feeds", m.feeds);
                    item->put("collected_on", m.collected);
                    item->put("collected_coins", accrued(m));
                    item->put("muted", m.muted);
                    list->add(item);
                }
                p.put("monsters", list);
                return p;
            }

            void save() {
                auto bytes = encodeObject(state());
                auto tmp = path;
                tmp += ".tmp";
                {
                    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                    if (!out ||
                        !out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()))
                        throw std::runtime_error("Cannot save local world");
                    out.close();
                    if (!out)
                        throw std::runtime_error("Cannot finish local world save");
                }
#ifdef _WIN32
                if (!MoveFileExW(tmp.c_str(), path.c_str(),
                                 MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                    throw std::runtime_error("Cannot replace local world save");
#else
                std::filesystem::rename(tmp, path);
#endif
            }

            SFSObjectWrapper dispatch(const std::string& cmd, const SFSObjectWrapper& p) {
                if (cmd == "libs") {
                    auto response = libraries;
                    response.put("ok", true);
                    // The request's last_updated is a long in the ARM client.
                    // Always return the local tables until incremental updates are reconstructed.
                    return response;
                }
                if (cmd == "gs_player")
                    return state();
                const int32_t x = p.getInt("pos_x", -1), y = p.getInt("pos_y", -1);
                auto previous = monsters;
                auto oldNext = nextId, oldCoins = coins, oldDiamonds = diamonds, oldFood = food,
                     oldXp = xp, oldEggId = eggId;
                auto oldEgg = egg;
                auto oldLaid = laid, oldHatches = hatches;
                auto id = p.getInt("user_monster_id", -1);
                auto m = std::find_if(monsters.begin(), monsters.end(),
                                      [&](const auto& v) { return v.id == id; });
                if (cmd == "gs_buy_egg") {
                    auto type = fromId(p.getInt("monster_id", -1));
                    if (type.empty() || !egg.empty() || monsters.size() >= 32)
                        return error("Cannot buy egg");
                    auto cost = game::localBalance::eggCost(type);
                    if (coins < cost)
                        return error("Not enough coins");
                    coins -= cost;
                    egg = type;
                    eggId = nextId++;
                    laid = now();
                    hatches = laid + game::localBalance::hatchSeconds(type);
                } else if (cmd == "gs_speed_up_hatching") {
                    if (egg.empty() || p.getInt("user_egg_id") != eggId || now() >= hatches ||
                        diamonds < 1)
                        return error("Cannot speed up egg");
                    --diamonds;
                    hatches = now();
                } else if (cmd == "gs_hatch_egg") {
                    if (egg.empty() || p.getInt("user_egg_id") != eggId || now() < hatches ||
                        monsters.size() >= 32 || !valid(x, y, -1))
                        return error("Egg or placement not ready");
                    monsters.push_back({nextId++, x, y, egg, 1, 0, now(), false});
                    egg.clear();
                    eggId = 0;
                    laid = hatches = 0;
                    xp += 20;
                } else if (cmd == "gs_sell_egg") {
                    if (egg.empty() || p.getInt("user_egg_id") != eggId || now() < hatches)
                        return error("Egg not ready");
                    coins += game::localBalance::eggCost(egg) / 2;
                    egg.clear();
                    eggId = 0;
                    laid = hatches = 0;
                } else if (cmd == "gs_move_monster") {
                    if (m == monsters.end() || !valid(x, y, id))
                        return error("Invalid monster move");
                    m->x = x;
                    m->y = y;
                } else if (cmd == "gs_collect_monster") {
                    if (m == monsters.end())
                        return error("Unknown monster");
                    auto value = accrued(*m);
                    if (value == 0)
                        return state();
                    coins += value;
                    m->collected = now();
                } else if (cmd == "gs_feed_monster") {
                    if (m == monsters.end() || m->level >= 15)
                        return error("Cannot feed monster");
                    auto cost = game::localBalance::feedCost(m->level);
                    if (food < cost)
                        return error("Not enough food");
                    food -= cost;
                    xp += 1;
                    if (++m->feeds == 4) {
                        m->feeds = 0;
                        ++m->level;
                    }
                } else if (cmd == "gs_mute_monster") {
                    if (m == monsters.end())
                        return error("Unknown monster");
                    m->muted = p.getBool("muted");
                } else if (cmd == "gs_sell_monster") {
                    if (m == monsters.end())
                        return error("Unknown monster");
                    coins += game::localBalance::eggCost(m->type) / 2;
                    monsters.erase(m);
                } else
                    return error("Unsupported local extension");
                try {
                    save();
                } catch (...) {
                    monsters = std::move(previous);
                    nextId = oldNext;
                    coins = oldCoins;
                    diamonds = oldDiamonds;
                    food = oldFood;
                    xp = oldXp;
                    eggId = oldEggId;
                    egg = std::move(oldEgg);
                    laid = oldLaid;
                    hatches = oldHatches;
                    return error("Cannot save local world");
                }
                return state();
            }
        };
    } // namespace

    struct LocalSFS::Impl {
        SocketLibrary library;
        Socket client, server;
        World world;
        std::string session;
        std::thread worker;

        Impl(const std::filesystem::path& save, std::string token, std::set<std::string> catalog,
             SFSObjectWrapper libraries, std::set<std::pair<int, int>> placement)
            : world(save, std::move(catalog), std::move(libraries), std::move(placement)),
              session(std::move(token)) {
            if (session.empty())
                throw std::invalid_argument("Missing local auth session");
            auto listener = tcp();
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            address.sin_port = 0;
            if (bind(listener.value, reinterpret_cast<sockaddr*>(&address), sizeof(address)) ||
                listen(listener.value, 1))
                throw std::runtime_error("Cannot bind local SFS listener");
            SockLength size = sizeof(address);
            if (getsockname(listener.value, reinterpret_cast<sockaddr*>(&address), &size))
                throw std::runtime_error("Cannot get local SFS port");
            client = tcp();
            if (connect(client.value, reinterpret_cast<sockaddr*>(&address), sizeof(address)))
                throw std::runtime_error("Cannot connect local SFS client");
            server = Socket(accept(listener.value, nullptr, nullptr));
            if (server.value == invalid)
                throw std::runtime_error("Cannot accept local SFS client");
            listener.close();
            timeout(client);
            // No receive deadline on the server: idle between gameplay commands is normal.
            worker = std::thread([this] { serve(); });
            try {
                SFSObjectWrapper p;
                p.put("api", "1.7.5");
                p.put("cl", "C++ API");
                p.put("bin", true);
                transmit(client, {0, 0, p});
                auto hello = receive(client);
                if (hello.controller != 0 || hello.action != 0 ||
                    hello.payload.getString("tk").empty())
                    throw std::runtime_error("Local SFS handshake failed");
                SFSObjectWrapper login;
                login.put("zn", "MySingingMonsters");
                login.put("un", "1");
                login.put("pw", "");
                auto credentials = std::make_shared<SFSObjectWrapper>();
                credentials->put("sessId", session);
                credentials->put("client_version", "1.0.2");
                login.put("p", credentials);
                transmit(client, {0, 1, login});
                auto result = receive(client);
                if (result.controller != 0 || result.action != 1 ||
                    result.payload.getInt("id", -1) != 1)
                    throw std::runtime_error("Local SFS login rejected");
            } catch (...) {
                stop();
                throw;
            }
        }

        ~Impl() {
            stop();
        }

        void stop() {
            client.stop();
            server.stop();
            if (worker.joinable())
                worker.join();
        }

        void serve() noexcept {
            try {
                auto hello = receive(server);
                if (hello.controller != 0 || hello.action != 0 || !hello.payload.getBool("bin"))
                    throw std::runtime_error("Invalid SFS handshake");
                SFSObjectWrapper p;
                p.put("tk", challenge());
                transmit(server, {0, 0, p});
                auto login = receive(server);
                auto credentials = login.payload.getSFSObj("p");
                if (login.controller != 0 || login.action != 1 ||
                    login.payload.getString("zn") != "MySingingMonsters" ||
                    login.payload.getString("un") != "1" || !credentials ||
                    credentials->getString("sessId") != session ||
                    credentials->getString("client_version") != "1.0.2") {
                    SFSObjectWrapper rejected;
                    rejected.put("ec", int16_t(1));
                    transmit(server, {0, 1, rejected});
                    return;
                }
                p = {};
                p.put("id", int32_t(1));
                transmit(server, {0, 1, p});
                for (;;) {
                    auto request = receive(server);
                    if (request.controller == 0 && request.action == 29)
                        continue;
                    if (request.controller != 1 || request.action != 13)
                        throw std::runtime_error("Unsupported SFS request");
                    auto command = request.payload.getString("c");
                    auto args = request.payload.getSFSObj("p");
                    if (command.empty() || !args)
                        throw std::runtime_error("Invalid SFS extension");
                    SFSObjectWrapper reply;
                    reply.put("c", command);
                    reply.put("p",
                              std::make_shared<SFSObjectWrapper>(world.dispatch(command, *args)));
                    transmit(server, {1, 12, reply});
                }
            } catch (...) {
                server.stop();
            }
        }

        SFSObjectWrapper request(const std::string& cmd, const SFSObjectWrapper& args) {
            SFSObjectWrapper p;
            p.put("c", cmd);
            p.put("r", int32_t(-1));
            p.put("p", std::make_shared<SFSObjectWrapper>(args));
            transmit(client, {1, 13, p});
            auto response = receive(client);
            auto body = response.payload.getSFSObj("p");
            if (response.controller != 1 || response.action != 12 ||
                response.payload.getString("c") != cmd || !body)
                throw std::runtime_error("Invalid local SFS response");
            return *body;
        }
    };

    LocalSFS::LocalSFS(const std::filesystem::path& save, std::string session,
                       std::set<std::string> catalog, sfs::SFSObjectWrapper libraries,
                       std::set<std::pair<int, int>> placement)
        : impl_(std::make_unique<Impl>(save, std::move(session), std::move(catalog),
                                       std::move(libraries), std::move(placement))) {}

    LocalSFS::~LocalSFS() = default;

    sfs::SFSObjectWrapper LocalSFS::request(const std::string& command,
                                            const sfs::SFSObjectWrapper& params) {
        return impl_->request(command, params);
    }
} // namespace network
