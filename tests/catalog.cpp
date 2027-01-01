#include "catalog.hpp"
#include <QCryptographicHash>
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); return 1; } } while (false)

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());
    QDir root(dir.path());
    auto write = [&](const QString& path, QByteArray content) {
        QFile file(root.filePath(path));
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    };
    for (auto folder : {"A","B","C","D"}) CHECK(root.mkpath(QString("Library/") + folder));
    CHECK(write("Library/A/game.json",R"({"id":"1","title":"Orchard","rom":"test.GBA","cover":"cover.png","lastPlayed":"2026-01-01T01:00:00Z"})"));
    CHECK(write("Library/A/test.GBA","fixture"));
    CHECK(write("Library/A/cover.png","fixture"));
    CHECK(write("Library/B/game.json",R"({"id":"2","title":"Orchard","rom":"test.gb","cover":"../../outside.png"})"));
    CHECK(write("Library/C/game.json","bad"));
    CHECK(write("Library/D/game.json",R"({"id":"1","title":"Duplicate","rom":"test.gb"})"));
    CHECK(write("outside.png","fixture"));
    CHECK(write("Wild%flower.gbc","fixture"));
    const auto sha = QCryptographicHash::hash("fixture",QCryptographicHash::Sha256).toHex();
    const QString stats = "Data/"+QString::fromLatin1(sha)+"/Profiles/default";
    CHECK(root.mkpath(stats));
    CHECK(write(stats+"/profile.json",QByteArray("{\"id\":1,\"playedMs\":125000,\"rom\":\"")+sha+"\"}"));
    {
        Catalog library(dir.path());
        CHECK(library.themeIndex() == 0 && library.themesList().size() == 3);
        CHECK(!library.saveTheme(3) && !library.saveTheme(-1));
        CHECK(write("Config/theme.txt","invalid") && library.themeIndex() == 0);
        CHECK(library.saveTheme(2));
        CHECK(library.games().size() == 2);
        CHECK(library.status().contains("3 skipped"));
        CHECK(root.remove("Library/D/game.json"));
        library.rebuild();
        CHECK(library.games().size() == 3);
        CHECK(library.status().contains("2 skipped"));
        CHECK(library.sortOrder() == 0);
        CHECK(write("Library/B/game.json",R"({"id":"2","title":"Orchard","rom":"test.gb","lastPlayed":"2099-01-01T00:00:00Z"})"));
        CHECK(library.rebuild());
        CHECK(library.games().first().toMap()["id"] == "game:2");
        CHECK(write("Library/B/game.json",R"({"id":"2","title":"Orchard","rom":"test.gb","cover":"../../outside.png"})"));
        CHECK(library.rebuild());
        library.setSortOrder(1);
        CHECK(library.games().first().toMap()["title"] == "Orchard");
        library.setSortOrder(2);
        CHECK(library.games().first().toMap()["title"] == "Wild%flower");
        library.filter("ORCHARD", "GBA", 0);
        CHECK(library.games().size() == 1);
        auto item = library.games().first().toMap();
        CHECK(item["cover"].toUrl().isLocalFile() && item["available"].toBool());
        library.favourite(item["id"].toString());
        library.filter("", "", 1);
        CHECK(library.games().size() == 1);
        library.filter("", "", 0);
        CHECK(library.games().size() == 3);
        library.filter("", "GB", 0);
        CHECK(library.games().size() == 1);
        item = library.games().first().toMap();
        CHECK(!item["available"].toBool() && item["cover"].toUrl().isEmpty());
        library.filter("%","",0);
        CHECK(library.games().size() == 1);
        CHECK(library.games().first().toMap()["cover"].toUrl().isEmpty());
        CHECK(library.games().first().toMap()["minutes"].toInt() == 2);
        const auto id = library.games().first().toMap()["id"].toString();
        auto history = library.history(id);
        CHECK(history["total"].toInt() == 125000 && history["rows"].toList().isEmpty());
        for (int i : {2,3}) {
            const auto path = stats + "/../" + QString::number(i);
            CHECK(root.mkpath(path));
            const auto fixture = QByteArray("{\"id\":")+QByteArray::number(i)+
                R"(,"playedMs":9000,"longestMs":8000,"sessionCount":2,"sessions":[{"at":)" +
                QByteArray::number(i*1000)+R"(,"ms":8000}],"rom":")"+sha+"\"}";
            CHECK(write(path+"/profile.json",fixture));
        }
        history = library.history(id);
        CHECK(history["total"].toInt() == 143000 && history["count"].toInt() == 4);
        CHECK(history["longest"].toInt() == 8000 && history["rows"].toList().size() == 2);
        CHECK(history["rows"].toList().first().toMap()["profile"].toString() == "Profile 3");
        CHECK(library.editCollection("create",""," RPG ").isEmpty());
        CHECK(library.collectionGames("RPG").size() == 3);
        CHECK(library.editCollection("toggle","RPG",id).isEmpty());
        CHECK(!library.editCollection("create","","rpg").isEmpty());
        CHECK(!library.editCollection("create","","  ").isEmpty());
        CHECK(library.editCollection("toggle","RPG","game:1").isEmpty());
        library.filter("Orchard","GBA",2,"RPG");
        CHECK(library.games().size() == 1);
        library.filter("%","",0);
        CHECK(write("Wild%flower.png","fixture"));
        library.rebuild();
        CHECK(library.games().size() == 1);
        CHECK(library.games().first().toMap()["cover"].toUrl().fileName() == "Wild%flower.png");
    }
    CHECK(root.rename("Library/A","Library/Renamed"));
    CHECK(write("Data/library.db","corrupt index"));
    Catalog restored(dir.path());
    CHECK(restored.themeIndex() == 2);
    CHECK(restored.sortOrder() == 2);
    restored.filter("", "", 2,"RPG");
    CHECK(restored.games().size() == 2);
    CHECK(restored.editCollection("rename","RPG","Adventure").isEmpty());
    CHECK(restored.editCollection("toggle","Adventure","game:1").isEmpty());
    restored.filter("", "", 2,"Adventure");
    CHECK(restored.games().size() == 1);
    CHECK(restored.editCollection("delete","Adventure","").isEmpty());
    CHECK(restored.collections().isEmpty());
    CHECK(write("Config/collections.json","bad"));
    CHECK(!restored.editCollection("create","","Game").isEmpty());
    restored.filter("", "", 1);
    CHECK(restored.games().size() == 1);
    CHECK(restored.games().first().toMap()["title"] == "Orchard");
    restored.favourite("game:1");
    CHECK(restored.games().isEmpty());
    CHECK(write("Config/favourites.json","broken"));
    restored.favourite("game:1");
    CHECK(restored.status().contains("Cannot update"));
    return 0;
}
