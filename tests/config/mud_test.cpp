#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "core/config/files.hpp"
#include "core/config/mud.hpp"
#include "support/temp_dir.hpp"

namespace fs = std::filesystem;
using namespace telnetica::config;

namespace {

  Mud maldorne() {
    Mud m;
    m.name     = "Maldorne";
    m.host     = "mud.maldorne.org";
    m.port     = 4000;
    m.encoding = "iso-8859-1";
    m.notes    = "Spanish";
    return m;
  }

  Mud named(std::string name) {
    Mud m  = maldorne();
    m.name = std::move(name);
    return m;
  }

}  // namespace

TEST_CASE("names become file names") {
  CHECK(slugify("Maldorne") == "maldorne");
  CHECK(slugify("Ñandú  MUD!") == "nandu-mud");
  CHECK(slugify("Aardwolf 2.0") == "aardwolf-2-0");
  CHECK(slugify("   ") == "");
}

TEST_CASE("ids are made unique") {
  const auto taken = [](std::string_view id) {
    return id == "maldorne" || id == "maldorne-2";
  };
  CHECK(makeMudId("Maldorne", taken) == "maldorne-3");
  CHECK(makeMudId("", [](std::string_view) { return false; }) == "mud");
}

TEST_CASE("an added MUD gets its own file and loads back") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  CHECK(lib.load().empty());
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  CHECK(*id == "maldorne");
  CHECK(fs::exists(dir / "maldorne.toml"));

  MudLibrary again(dir.path());
  CHECK(again.load().empty());
  REQUIRE(again.muds().size() == 1);
  Mud expected = maldorne();
  expected.id  = "maldorne";
  CHECK(again.muds()[0] == expected);
}

TEST_CASE("MUDs are listed by name, ignoring case and accents") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  REQUIRE(lib.add(named("zeta")));
  REQUIRE(lib.add(named("Ébano")));
  REQUIRE(lib.add(named("alpha")));
  REQUIRE(lib.muds().size() == 3);
  CHECK(lib.muds()[0].name == "alpha");
  CHECK(lib.muds()[1].name == "Ébano");
  CHECK(lib.muds()[2].name == "zeta");
}

TEST_CASE("a duplicate name is refused, ignoring case and accents") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  REQUIRE(lib.add(named("Ñu")));
  CHECK(lib.add(named("NU")).error() == MudError::DuplicateName);
  CHECK(lib.add(named("  ñu  ")).error() == MudError::DuplicateName);
}

TEST_CASE("an empty name is refused") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  CHECK(lib.add(named("   ")).error() == MudError::EmptyName);
}

TEST_CASE("updating keeps the id and rewrites the file") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  Mud changed  = *lib.find(*id);
  changed.name = "Maldorne ES";
  changed.port = 5000;
  REQUIRE(lib.update(changed));

  MudLibrary again(dir.path());
  again.load();
  REQUIRE(again.muds().size() == 1);
  CHECK(again.muds()[0].id == "maldorne");
  CHECK(again.muds()[0].name == "Maldorne ES");
  CHECK(again.muds()[0].port == 5000);
}

TEST_CASE("renaming to another MUD's name is refused") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  REQUIRE(lib.add(named("One")));
  const auto two = lib.add(named("Two"));
  REQUIRE(two);
  Mud changed  = *lib.find(*two);
  changed.name = "one";
  CHECK(lib.update(changed).error() == MudError::DuplicateName);
  Mud unknown = maldorne();
  unknown.id  = "nope";
  CHECK(lib.update(unknown).error() == MudError::NotFound);
}

TEST_CASE("a removed MUD comes back with undo, once") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  REQUIRE(lib.remove(*id));
  CHECK(lib.muds().empty());
  CHECK_FALSE(fs::exists(dir / "maldorne.toml"));
  CHECK(lib.canUndo());
  REQUIRE(lib.lastRemoved());
  CHECK(lib.lastRemoved()->id == "maldorne");

  const auto back = lib.undoRemove();
  REQUIRE(back);
  CHECK(*back == "maldorne");
  CHECK(fs::exists(dir / "maldorne.toml"));
  CHECK(lib.muds().size() == 1);
  CHECK_FALSE(lib.canUndo());
  CHECK(lib.lastRemoved() == nullptr);
  CHECK(lib.undoRemove().error() == MudError::NotFound);
}

TEST_CASE("only the last deletion can be undone") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto a = lib.add(named("A"));
  const auto b = lib.add(named("B"));
  REQUIRE(a);
  REQUIRE(b);
  REQUIRE(lib.remove(*a));
  REQUIRE(lib.remove(*b));
  CHECK(lib.undoRemove() == *b);
  CHECK_FALSE(lib.canUndo());
}

TEST_CASE("undo is refused when the name has been taken meanwhile") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  REQUIRE(lib.remove(*id));
  REQUIRE(lib.add(maldorne()));
  CHECK(lib.undoRemove().error() == MudError::DuplicateName);
  CHECK(lib.lastRemoved() == nullptr);
}

TEST_CASE("a broken MUD file is reported, left out and never overwritten") {
  test_support::TempDir dir;
  const std::string     broken = "name = \"Maldorne\"\nhost = \n";
  REQUIRE(writeFileAtomic(dir / "maldorne.toml", broken));
  MudLibrary lib(dir.path());
  const auto problems = lib.load();
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].file == dir / "maldorne.toml");
  CHECK(problems[0].line == 2);
  CHECK(problems[0].code == ProblemCode::Parse);
  CHECK(lib.muds().empty());

  const auto id = lib.add(maldorne());
  REQUIRE(id);
  CHECK(*id == "maldorne-2");
  CHECK(readFile(dir / "maldorne.toml") == broken);
}

TEST_CASE("a MUD file whose host has a user name is a problem") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml",
                          "name = \"A\"\nport = 4000\nhost = \"me@h\"\n"));
  MudLibrary lib(dir.path());
  const auto problems = lib.load();
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].line == 3);
  CHECK(problems[0].code == ProblemCode::BadHost);
  CHECK(lib.muds().empty());
}

TEST_CASE("a MUD file without a host or with a bad port is a problem") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml", "name = \"A\"\nport = 4000\n"));
  REQUIRE(writeFileAtomic(dir / "b.toml",
                          "name = \"B\"\nhost = \"h\"\nport = 70000\n"));
  MudLibrary lib(dir.path());
  const auto problems = lib.load();
  REQUIRE(problems.size() == 2);
  CHECK(problems[0].file == dir / "a.toml");
  CHECK(problems[0].code == ProblemCode::MissingHost);
  CHECK(problems[1].file == dir / "b.toml");
  CHECK(problems[1].line == 3);
  CHECK(problems[1].code == ProblemCode::BadPort);
  CHECK(lib.muds().empty());
}

TEST_CASE("files that are not TOML are ignored") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "notes.txt", "anything"));
  MudLibrary lib(dir.path());
  CHECK(lib.load().empty());
  CHECK(lib.muds().empty());
}

TEST_CASE("a missing directory is an empty library") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path() / "muds");
  CHECK(lib.load().empty());
  REQUIRE(lib.add(maldorne()));
  CHECK(fs::exists(dir.path() / "muds" / "maldorne.toml"));
}

TEST_CASE("names that are not file names become safe slugs") {
  CHECK(slugify("..") == "");
  CHECK(slugify("/") == "");
  CHECK(slugify("../etc/passwd") == "etc-passwd");
  CHECK(makeMudId("..", [](std::string_view) { return false; }) == "mud");
  const std::string longName(200, 'x');
  CHECK(slugify(longName) == std::string(40, 'x'));
  const std::string slug = slugify(std::string(39, 'a') + " bcd");
  CHECK(slug == std::string(39, 'a'));
}

TEST_CASE("decomposed accents slugify like composed ones") {
  CHECK(slugify("N\xCC\x83" "andu\xCC\x81") == "nandu");
}

TEST_CASE("Windows device names are never ids") {
  const auto never = [](std::string_view) { return false; };
  CHECK(makeMudId("CON", never) == "con-2");
  CHECK(makeMudId("prn", never) == "prn-2");
  CHECK(makeMudId("Aux", never) == "aux-2");
  CHECK(makeMudId("nul", never) == "nul-2");
  CHECK(makeMudId("COM1", never) == "com1-2");
  CHECK(makeMudId("lpt9", never) == "lpt9-2");
  CHECK(makeMudId("com10", never) == "com10");
  CHECK(makeMudId("console", never) == "console");
  CHECK(isReservedDeviceName("LpT3"));
  CHECK_FALSE(isReservedDeviceName("com0"));
}

TEST_CASE("adding checks the host and port like loading does") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  Mud noHost = maldorne();
  noHost.host = "   ";
  CHECK(lib.add(noHost).error() == MudError::MissingHost);
  Mud noPort = maldorne();
  noPort.port = 0;
  CHECK(lib.add(noPort).error() == MudError::BadPort);
  CHECK(lib.muds().empty());
  CHECK(fs::is_empty(dir.path()));

  Mud spaced = maldorne();
  spaced.host = "  mud.maldorne.org ";
  const auto id = lib.add(spaced);
  REQUIRE(id);
  CHECK(lib.find(*id)->host == "mud.maldorne.org");
}

TEST_CASE("the address rules are the ones loading uses") {
  CHECK(checkAddress("h", 1));
  CHECK(checkAddress("h", 65535));
  CHECK(checkAddress(" \t", 4000).error() == MudError::MissingHost);
  CHECK(checkAddress("h", 0).error() == MudError::BadPort);
  CHECK(checkAddress("h", 65536).error() == MudError::BadPort);
  CHECK(checkAddress("", 0).error() == MudError::MissingHost);
}

TEST_CASE("a host has no user name, path, spaces or control characters") {
  for (const char *bad : {"user@mud.org", "mud.org/path", "mud\\org", "mud org",
                          "mud\torg", "mud\x01org", "mud\x7Forg",
                          "mud\xC2\x85org", "http://mud.org"}) {
    CAPTURE(bad);
    CHECK(checkAddress(bad, 4000).error() == MudError::BadHost);
  }
  for (const char *good : {"mud.maldorne.org", " padded.org ", "127.0.0.1", "::1",
                           "[::1]", "fe80::1%en0", "2001:db8::ff",
                           "\xC3\xB1" "and\xC3\xBA.es", "xn--and-6ma2c.es"}) {
    CAPTURE(good);
    CHECK(checkAddress(good, 4000));
  }
}

TEST_CASE("updating checks the host and port and keeps the file") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  const std::string before = *readFile(dir / "maldorne.toml");
  Mud changed  = *lib.find(*id);
  changed.host = "";
  CHECK(lib.update(changed).error() == MudError::MissingHost);
  changed      = *lib.find(*id);
  changed.port = 0;
  CHECK(lib.update(changed).error() == MudError::BadPort);
  CHECK(readFile(dir / "maldorne.toml") == before);
  CHECK(lib.find(*id)->port == 4000);
}

TEST_CASE("updating to an empty name is refused") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  Mud changed  = *lib.find(*id);
  changed.name = " \t ";
  CHECK(lib.update(changed).error() == MudError::EmptyName);
  CHECK(lib.find(*id)->name == "Maldorne");
}

TEST_CASE("removing an unknown MUD is refused") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  REQUIRE(lib.add(maldorne()));
  CHECK(lib.remove("nope").error() == MudError::NotFound);
  CHECK(lib.muds().size() == 1);
  CHECK_FALSE(lib.canUndo());
}

TEST_CASE("a file with the name of a loaded MUD is a problem") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "a.toml",
                          "name = \"Ñu\"\nhost = \"h\"\nport = 1\n"));
  REQUIRE(writeFileAtomic(dir / "b.toml",
                          "host = \"h\"\nname = \"NU\"\nport = 2\n"));
  MudLibrary lib(dir.path());
  const auto problems = lib.load();
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].file == dir / "b.toml");
  CHECK(problems[0].line == 2);
  CHECK(problems[0].code == ProblemCode::DuplicateName);
  CHECK(problems[0].detail == "Ñu");
  CHECK(describe(problems[0]) == "a MUD named Ñu already exists");
  REQUIRE(lib.muds().size() == 1);
  CHECK(lib.muds()[0].id == "a");

  const auto id = lib.add(named("b"));
  REQUIRE(id);
  CHECK(*id == "b-2");
  CHECK(readFile(dir / "b.toml") == "host = \"h\"\nname = \"NU\"\nport = 2\n");
}

TEST_CASE("a removed MUD keeps its id while it can be undone") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  REQUIRE(lib.remove(*id));
  const auto other = lib.add(named("maldorne!"));
  REQUIRE(other);
  CHECK(*other == "maldorne-2");
  REQUIRE(lib.remove(*other));
  // The first removal can no longer be undone: its id is free again.
  const auto third = lib.add(named("Maldorne"));
  REQUIRE(third);
  CHECK(*third == "maldorne");
  CHECK(lib.undoRemove() == "maldorne-2");
}

TEST_CASE("undo gives back the original id") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  REQUIRE(lib.remove(*id));
  const auto other = lib.add(named("Maldorne!"));
  REQUIRE(other);
  CHECK(*other == "maldorne-2");
  CHECK(lib.undoRemove() == "maldorne");
  REQUIRE(lib.find("maldorne"));
  CHECK(lib.find("maldorne")->name == "Maldorne");
}

TEST_CASE("a failed undo cannot be tried again") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  REQUIRE(lib.remove(*id));
  const auto again = lib.add(maldorne());
  REQUIRE(again);
  CHECK(*again == "maldorne-2");
  CHECK(lib.undoRemove().error() == MudError::DuplicateName);
  CHECK_FALSE(lib.canUndo());
  CHECK(lib.undoRemove().error() == MudError::NotFound);
}

// Windows keeps listing a folder whatever std::filesystem::permissions
// says (it only sets the read-only attribute); taking the right away needs
// an ACL.
#if !defined(_WIN32)
TEST_CASE("a directory that cannot be listed is a problem") {
  test_support::TempDir dir;
  const auto            muds = dir.path() / "muds";
  fs::create_directories(muds);
  REQUIRE(writeFileAtomic(muds / "a.toml",
                          "name = \"A\"\nhost = \"h\"\nport = 1\n"));
  fs::permissions(muds, fs::perms::none);
  MudLibrary lib(muds);
  std::vector<ConfigProblem> problems;
  CHECK_NOTHROW(problems = lib.load());
  fs::permissions(muds, fs::perms::owner_all);
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].file == muds);
  CHECK(problems[0].line == 0);
  CHECK(problems[0].code == ProblemCode::FolderUnreadable);
  CHECK(problems[0].error);
  CHECK(lib.muds().empty());
}
#endif

TEST_CASE("a MUD keeps its transport, telnet when the file has none") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  Mud secure       = named("Secure");
  secure.port      = 4443;
  secure.transport = telnetica::TransportKind::Tls;
  REQUIRE(lib.add(secure));
  REQUIRE(writeFileAtomic(
      dir / "old.toml",
      "name = \"Old\"\nhost = \"old.example.org\"\nport = 23\n"));
  MudLibrary again(dir.path());
  CHECK(again.load().empty());
  REQUIRE(again.findByName("Secure"));
  CHECK(again.findByName("Secure")->transport == telnetica::TransportKind::Tls);
  REQUIRE(again.findByName("Old"));
  CHECK(again.findByName("Old")->transport == telnetica::TransportKind::Telnet);
  CHECK(readFile(dir / "secure.toml")->find("transport = 'tls'") !=
        std::string::npos);
}

TEST_CASE("a MUD with a transport this version does not know is left out") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "web.toml",
                          "name = \"Web\"\nhost = \"web.example.org\"\n"
                          "port = 443\ntransport = \"quic\"\n"));
  MudLibrary lib(dir.path());
  const auto problems = lib.load();
  CHECK(lib.muds().empty());
  REQUIRE(problems.size() == 1);
  CHECK(problems[0].code == ProblemCode::UnknownTransport);
  CHECK(problems[0].detail == "quic");
  CHECK(problems[0].line == 4);
  // Its id stays taken, so nothing overwrites the file.
  REQUIRE(lib.add(named("Web")));
  CHECK(lib.muds()[0].id != "web");
}

TEST_CASE("a WebSocket MUD keeps its path and subprotocol") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  Mud web         = named("Web");
  web.port        = 443;
  web.transport   = telnetica::TransportKind::Wss;
  web.path        = "mud/socket";
  web.subprotocol = " telnet ";
  REQUIRE(lib.add(web));
  Mud plain       = named("Plain");
  plain.port      = 4002;
  plain.transport = telnetica::TransportKind::Ws;
  REQUIRE(lib.add(plain));
  const auto text = readFile(dir / "web.toml");
  REQUIRE(text);
  CHECK(text->find("transport = 'wss'") != std::string::npos);
  CHECK(text->find("path = '/mud/socket'") != std::string::npos);
  CHECK(text->find("subprotocol = 'telnet'") != std::string::npos);
  CHECK(readFile(dir / "plain.toml")->find("subprotocol") == std::string::npos);
  // A telnet MUD has neither.
  REQUIRE(lib.add(named("Telnet")));
  CHECK(readFile(dir / "telnet.toml")->find("path") == std::string::npos);

  MudLibrary again(dir.path());
  CHECK(again.load().empty());
  const Mud *w = again.findByName("Web");
  REQUIRE(w);
  CHECK(w->transport == telnetica::TransportKind::Wss);
  CHECK(w->path == "/mud/socket");
  CHECK(w->subprotocol == "telnet");
  const Mud *p = again.findByName("Plain");
  REQUIRE(p);
  CHECK(p->transport == telnetica::TransportKind::Ws);
  CHECK(p->path == "/");
  CHECK(p->subprotocol.empty());
}

TEST_CASE("a WebSocket path or subprotocol that cannot be used falls back") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(
      dir / "web.toml",
      "name = \"Web\"\nhost = \"h\"\nport = 443\ntransport = \"wss\"\n"
      "path = \"/a b\"\nsubprotocol = \"x y\"\n"));
  MudLibrary lib(dir.path());
  CHECK(lib.load().empty());
  REQUIRE(lib.findByName("Web"));
  CHECK(lib.findByName("Web")->path == "/");
  CHECK(lib.findByName("Web")->subprotocol.empty());
  Mud bad       = named("Bad");
  bad.transport = telnetica::TransportKind::Ws;
  bad.path      = "/with space";
  CHECK(lib.add(bad).error() == MudError::BadPath);
}

TEST_CASE("WebSocket paths are sent as typed, with a leading slash") {
  CHECK(normalizePath("") == "/");
  CHECK(normalizePath("  ") == "/");
  CHECK(normalizePath("ws") == "/ws");
  CHECK(normalizePath(" /ws?token=1 ") == "/ws?token=1");
  CHECK(normalizePath("/ñ") == "/%C3%B1");
  CHECK_FALSE(normalizePath("/a b"));
  CHECK_FALSE(normalizePath("/a#b"));
  CHECK_FALSE(normalizePath("/a\tb"));
}

TEST_CASE("subprotocols are HTTP tokens separated by commas") {
  CHECK(isSubprotocolList(""));
  CHECK(isSubprotocolList("telnet"));
  CHECK(isSubprotocolList("binary, base64"));
  CHECK(isSubprotocolList("v1.mud.example"));
  CHECK_FALSE(isSubprotocolList("a b"));
  CHECK_FALSE(isSubprotocolList("a,,b"));
  CHECK_FALSE(isSubprotocolList("a,"));
  CHECK_FALSE(isSubprotocolList("a;b"));
}

TEST_CASE("a MUD keeps its characters, in order, without passwords") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  Mud mud        = maldorne();
  mud.characters = {{.name = " Zoe ", .autoLogin = true},
                    {.name = "Ánxel", .autoLogin = false}};
  REQUIRE(lib.add(mud));
  const auto text = readFile(dir / "maldorne.toml");
  REQUIRE(text);
  CHECK(text->find("[[characters]]") != std::string::npos);
  CHECK(text->find("name = 'Zoe'") != std::string::npos);
  CHECK(text->find("auto_login = false") != std::string::npos);
  CHECK(text->find("password") == std::string::npos);

  MudLibrary again(dir.path());
  CHECK(again.load().empty());
  const Mud *m = again.find("maldorne");
  REQUIRE(m);
  REQUIRE(m->characters.size() == 2);
  CHECK(m->characters[0] == Character{.name = "Zoe", .autoLogin = true});
  CHECK(m->characters[1] == Character{.name = "Ánxel", .autoLogin = false});
  CHECK(findCharacter(*m, "anxel") == &m->characters[1]);
  CHECK(findCharacter(*m, "nobody") == nullptr);
}

TEST_CASE("a MUD without characters writes none") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  REQUIRE(lib.add(maldorne()));
  CHECK(readFile(dir / "maldorne.toml")->find("characters") ==
        std::string::npos);
}

TEST_CASE("character names are checked when saving") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  Mud mud        = maldorne();
  mud.characters = {{.name = "  "}};
  CHECK(lib.add(mud).error() == MudError::EmptyCharacterName);
  mud.characters = {{.name = "Zoe"}, {.name = "ZOÉ"}};
  CHECK(lib.add(mud).error() == MudError::DuplicateCharacterName);
  mud.characters = {{.name = "Zoe\nlook"}};
  CHECK(lib.add(mud).error() == MudError::BadCharacterName);
  CHECK_FALSE(fs::exists(dir / "maldorne.toml"));

  mud.characters = {{.name = "Zoe"}};
  REQUIRE(lib.add(mud));
  Mud changed        = *lib.find("maldorne");
  changed.characters = {{.name = "Zoe"}, {.name = "zoe"}};
  CHECK(lib.update(changed).error() == MudError::DuplicateCharacterName);
  CHECK(lib.find("maldorne")->characters.size() == 1);
}

TEST_CASE("characters that cannot be used are left out when loading") {
  test_support::TempDir dir;
  REQUIRE(writeFileAtomic(dir / "m.toml", "name = 'M'\n"
                                          "host = 'h'\n"
                                          "port = 23\n"
                                          "[[characters]]\n"
                                          "name = 'Zoe'\n"
                                          "[[characters]]\n"
                                          "name = ''\n"
                                          "[[characters]]\n"
                                          "auto_login = true\n"
                                          "[[characters]]\n"
                                          "name = 'zoe'\n"
                                          "auto_login = false\n"
                                          "[[characters]]\n"
                                          "name = 'Ana'\n"
                                          "auto_login = false\n"));
  MudLibrary lib(dir.path());
  CHECK(lib.load().empty());
  const Mud *m = lib.find("m");
  REQUIRE(m);
  REQUIRE(m->characters.size() == 2);
  CHECK(m->characters[0] == Character{.name = "Zoe", .autoLogin = true});
  CHECK(m->characters[1] == Character{.name = "Ana", .autoLogin = false});
}

TEST_CASE("a MUD file without a last connection loads as never connected") {
  test_support::TempDir dir;
  {
    std::ofstream f(dir / "old.toml");
    f << "name = \"Old\"\nhost = \"old.example.org\"\nport = 4000\n";
  }
  MudLibrary lib(dir.path());
  CHECK(lib.load().empty());
  REQUIRE(lib.muds().size() == 1);
  CHECK_FALSE(lib.muds()[0].lastConnected);
  CHECK(lib.muds()[0].lastCharacter.empty());
}

TEST_CASE("marking a connection saves the time and the character") {
  using namespace std::chrono;
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  Mud m         = maldorne();
  m.characters  = {{.name = "Ana"}};
  const auto id = lib.add(m);
  REQUIRE(id);
  const auto when = sys_days{2026y / December / 30} + 21h;
  REQUIRE(lib.markConnected(*id, "Ana", when));

  MudLibrary again(dir.path());
  again.load();
  REQUIRE(again.muds().size() == 1);
  CHECK(again.muds()[0].lastConnected == when);
  CHECK(again.muds()[0].lastCharacter == "Ana");
  CHECK(again.muds()[0].notes == "Spanish");  // the rest is kept
}

TEST_CASE("marking an unknown MUD is refused") {
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  CHECK(
      lib.markConnected("nope", "", std::chrono::system_clock::now()).error() ==
      MudError::NotFound);
}

TEST_CASE("editing a MUD keeps its last connection") {
  using namespace std::chrono;
  test_support::TempDir dir;
  MudLibrary            lib(dir.path());
  lib.load();
  const auto id = lib.add(maldorne());
  REQUIRE(id);
  const auto when = sys_days{2026y / December / 30} + 21h;
  REQUIRE(lib.markConnected(*id, "", when));
  Mud changed  = *lib.find(*id);
  changed.port = 5000;
  REQUIRE(lib.update(changed));
  CHECK(lib.find(*id)->lastConnected == when);
}
