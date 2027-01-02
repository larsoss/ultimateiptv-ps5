#include "ui/app.hpp"
#include "core/text.hpp"
#include "third_party/qrcodegen.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <map>
#include <unordered_map>

namespace ui4 {
namespace {
const Color ACCENT = rgb(0xFF9A4D), DARK = rgb(0x1A0F08), WHITE = rgb(0xF6F1EC), SOFT = rgb(0xB9AEA4);
constexpr float RAIL = 152, LEFT = 200;
constexpr int COLS = 6, ROWS = 3, TILES = 7, RAILS = 6, GUIDE = 8, PICK_COLS = 3, PICK_ROWS = 11, EPISODES = 5;
const std::map<std::string, std::map<std::string, std::string>> TEXTS = {
    { "en", { { "specials", "Specials" }, { "episode", "Episode" }, { "newest", "Recently added" }, { "scan", "To set up your playlist: scan the QR code with your phone" }, { "loading", "Loading…" }, { "noreviews", "There are no reviews yet" }, { "back", "Watch back" }, { "later", "Later" }, { "nowon", "Now" }, { "noguide", "No programme information" }, { "nothing", "Nothing found in your playlist" }, { "typehere", "Type a title or a channel" }, { "clear", "clear" }, { "space", "space" }, { "channels", "Channels" }, { "forget", "Remove from Continue watching" }, { "reviews", "Reviews" }, { "favorite", "Favourite" }, { "favorites", "Favourites" }, { "guide", "TV guide" }, { "search", "Search" }, { "cast", "Cast" }, { "settings", "Settings" }, { "movies", "Movies" }, { "series", "Series" }, { "live", "Live TV" }, { "cats", "Categories" }, { "continue", "Continue watching" }, { "watch", "Watch" }, { "resume", "Continue" }, { "restart", "From the start" }, { "season", "Season" }, { "empty", "There is nothing here in your playlist" }, { "other", "Other" }, { "setup", "Set up your playlist: on your phone or PC, open" } } },
    { "nl", { { "specials", "Specials" }, { "episode", "Aflevering" }, { "newest", "Nieuw toegevoegd" }, { "scan", "Je lijst instellen: scan de QR-code met je telefoon" }, { "loading", "Laden…" }, { "noreviews", "Er zijn nog geen recensies" }, { "back", "Terugkijken" }, { "later", "Straks" }, { "nowon", "Nu" }, { "noguide", "Geen programma-informatie" }, { "nothing", "Niets gevonden in je lijst" }, { "typehere", "Typ een titel of zender" }, { "clear", "wissen" }, { "space", "spatie" }, { "channels", "Zenders" }, { "forget", "Uit Verder kijken" }, { "reviews", "Recensies" }, { "favorite", "Favoriet" }, { "favorites", "Favorieten" }, { "guide", "Tv-gids" }, { "search", "Zoeken" }, { "cast", "Hoofdrollen" }, { "settings", "Instellingen" }, { "movies", "Films" }, { "series", "Series" }, { "live", "Live TV" }, { "cats", "Categorieën" }, { "continue", "Verder kijken" }, { "watch", "Kijken" }, { "resume", "Verder" }, { "restart", "Vanaf het begin" }, { "season", "Seizoen" }, { "empty", "Hier staat niets in je lijst" }, { "other", "Overig" }, { "setup", "Je lijst instellen: open op je telefoon of pc" } } },
    { "de", { { "specials", "Specials" }, { "episode", "Folge" }, { "newest", "Neu hinzugefügt" }, { "scan", "Playlist einrichten: Scanne den QR-Code mit dem Handy" }, { "loading", "Laden…" }, { "noreviews", "Noch keine Rezensionen" }, { "back", "Zurückschauen" }, { "later", "Danach" }, { "nowon", "Jetzt" }, { "noguide", "Keine Programminformationen" }, { "nothing", "Nichts in deiner Liste gefunden" }, { "typehere", "Titel oder Sender eingeben" }, { "clear", "löschen" }, { "space", "Leerz." }, { "channels", "Sender" }, { "forget", "Aus Weiterschauen" }, { "reviews", "Rezensionen" }, { "favorite", "Favorit" }, { "favorites", "Favoriten" }, { "guide", "TV-Guide" }, { "search", "Suche" }, { "cast", "Besetzung" }, { "settings", "Einstellungen" }, { "movies", "Filme" }, { "series", "Serien" }, { "live", "Live-TV" }, { "cats", "Kategorien" }, { "continue", "Weiterschauen" }, { "watch", "Ansehen" }, { "resume", "Weiter" }, { "restart", "Von Anfang an" }, { "season", "Staffel" }, { "empty", "Hier ist nichts in deiner Liste" }, { "other", "Sonstige" }, { "setup", "Liste einrichten: am Handy oder PC öffnen" } } },
    { "fr", { { "specials", "Hors-série" }, { "episode", "Épisode" }, { "newest", "Ajouts récents" }, { "scan", "Configure ta liste : scanne le QR code avec ton téléphone" }, { "loading", "Chargement…" }, { "noreviews", "Pas encore de critiques" }, { "back", "Revoir" }, { "later", "Ensuite" }, { "nowon", "Maintenant" }, { "noguide", "Pas d’informations" }, { "nothing", "Rien trouvé dans ta liste" }, { "typehere", "Saisis un titre ou une chaîne" }, { "clear", "effacer" }, { "space", "espace" }, { "channels", "Chaînes" }, { "forget", "Retirer de Continuer" }, { "reviews", "Critiques" }, { "favorite", "Favori" }, { "favorites", "Favoris" }, { "guide", "Guide TV" }, { "search", "Recherche" }, { "cast", "Distribution" }, { "settings", "Réglages" }, { "movies", "Films" }, { "series", "Séries" }, { "live", "TV en direct" }, { "cats", "Catégories" }, { "continue", "Continuer" }, { "watch", "Regarder" }, { "resume", "Reprendre" }, { "restart", "Depuis le début" }, { "season", "Saison" }, { "empty", "Rien ici dans ta liste" }, { "other", "Autres" }, { "setup", "Pour régler ta liste, ouvre sur ton téléphone ou PC" } } },
    { "es", { { "specials", "Especiales" }, { "episode", "Episodio" }, { "newest", "Añadidos recientemente" }, { "scan", "Configura tu lista: escanea el código QR con el móvil" }, { "loading", "Cargando…" }, { "noreviews", "Aún no hay reseñas" }, { "back", "Ver de nuevo" }, { "later", "Después" }, { "nowon", "Ahora" }, { "noguide", "Sin información" }, { "nothing", "No se ha encontrado nada en tu lista" }, { "typehere", "Escribe un título o un canal" }, { "clear", "borrar" }, { "space", "espacio" }, { "channels", "Canales" }, { "forget", "Quitar de Seguir viendo" }, { "reviews", "Reseñas" }, { "favorite", "Favorito" }, { "favorites", "Favoritos" }, { "guide", "Guía TV" }, { "search", "Buscar" }, { "cast", "Reparto" }, { "settings", "Ajustes" }, { "movies", "Películas" }, { "series", "Series" }, { "live", "TV en directo" }, { "cats", "Categorías" }, { "continue", "Seguir viendo" }, { "watch", "Ver" }, { "resume", "Continuar" }, { "restart", "Desde el principio" }, { "season", "Temporada" }, { "empty", "No hay nada aquí en tu lista" }, { "other", "Otros" }, { "setup", "Para configurar tu lista, abre en tu móvil o PC" } } },
    { "pt", { { "specials", "Especiais" }, { "episode", "Episódio" }, { "newest", "Adicionados recentemente" }, { "scan", "Configure a sua lista: escaneie o QR code com o celular" }, { "loading", "Carregando…" }, { "noreviews", "Ainda não há críticas" }, { "back", "Rever" }, { "later", "Depois" }, { "nowon", "Agora" }, { "noguide", "Sem informações do programa" }, { "nothing", "Nada encontrado na sua lista" }, { "typehere", "Digite um título ou um canal" }, { "clear", "apagar" }, { "space", "espaço" }, { "channels", "Canais" }, { "forget", "Remover de Continuar" }, { "reviews", "Críticas" }, { "favorite", "Favorito" }, { "favorites", "Favoritos" }, { "guide", "Guia de TV" }, { "search", "Buscar" }, { "cast", "Elenco" }, { "settings", "Ajustes" }, { "movies", "Filmes" }, { "series", "Séries" }, { "live", "TV ao vivo" }, { "cats", "Categorias" }, { "continue", "Continuar assistindo" }, { "watch", "Assistir" }, { "resume", "Continuar" }, { "restart", "Do começo" }, { "season", "Temporada" }, { "empty", "Não há nada aqui na sua lista" }, { "other", "Outros" }, { "setup", "Para configurar a sua lista, abra no celular ou PC" } } },
    { "tr", { { "specials", "Özel bölümler" }, { "episode", "Bölüm" }, { "newest", "Yeni eklenenler" }, { "scan", "Listenizi ayarlayın: QR kodunu telefonunuzla tarayın" }, { "loading", "Yükleniyor…" }, { "noreviews", "Henüz yorum yok" }, { "back", "Tekrar izle" }, { "later", "Sonra" }, { "nowon", "Şimdi" }, { "noguide", "Program bilgisi yok" }, { "nothing", "Listenizde hiçbir şey bulunamadı" }, { "typehere", "Bir ad ya da kanal yazın" }, { "clear", "temizle" }, { "space", "boşluk" }, { "channels", "Kanallar" }, { "forget", "Devam et’ten kaldır" }, { "reviews", "Yorumlar" }, { "favorite", "Favori" }, { "favorites", "Favoriler" }, { "guide", "TV rehberi" }, { "search", "Ara" }, { "cast", "Oyuncular" }, { "settings", "Ayarlar" }, { "movies", "Filmler" }, { "series", "Diziler" }, { "live", "Canlı TV" }, { "cats", "Kategoriler" }, { "continue", "İzlemeye devam et" }, { "watch", "İzle" }, { "resume", "Devam et" }, { "restart", "Baştan" }, { "season", "Sezon" }, { "empty", "Listenizde burada bir şey yok" }, { "other", "Diğer" }, { "setup", "Listenizi ayarlamak için telefon ya da bilgisayarda açın" } } },
    { "ar", { { "specials", "حلقات خاصة" }, { "episode", "الحلقة" }, { "newest", "أُضيف حديثًا" }, { "scan", "لإعداد قائمتك امسح رمز QR بهاتفك" }, { "loading", "جارٍ التحميل…" }, { "noreviews", "لا توجد مراجعات بعد" }, { "back", "إعادة" }, { "later", "لاحقًا" }, { "nowon", "الآن" }, { "noguide", "لا توجد معلومات عن البرنامج" }, { "nothing", "لم يُعثر على شيء في قائمتك" }, { "typehere", "اكتب عنوانًا أو اسم قناة" }, { "clear", "مسح" }, { "space", "مسافة" }, { "channels", "القنوات" }, { "forget", "إزالة من المتابعة" }, { "reviews", "المراجعات" }, { "favorite", "مفضل" }, { "favorites", "المفضلة" }, { "guide", "دليل البرامج" }, { "search", "بحث" }, { "cast", "الممثلون" }, { "settings", "الإعدادات" }, { "movies", "أفلام" }, { "series", "مسلسلات" }, { "live", "البث المباشر" }, { "cats", "الفئات" }, { "continue", "متابعة المشاهدة" }, { "watch", "مشاهدة" }, { "resume", "متابعة" }, { "restart", "من البداية" }, { "season", "الموسم" }, { "empty", "لا يوجد شيء هنا في قائمتك" }, { "other", "أخرى" }, { "setup", "لإعداد قائمتك افتح على هاتفك أو حاسوبك" } } } };
void icon(Canvas& c, int which, float x, float y, float s, Color k) {      // 0 movies, 1 series, 2 live; drawn on a 96 grid
    auto L = [&](float a, float b, float d, float e, Color q) { c.line(x + a * s, y + b * s, x + d * s, y + e * s, 6 * s, q); };
    auto B = [&](float a, float b, float w, float h, Color q) { c.border({ x + (a - 3) * s, y + (b - 3) * s, (w + 6) * s, (h + 6) * s }, 10 * s, 6 * s, q); };
    if (which == 0) { B(12, 38, 72, 46, k); L(12, 38, 78, 20, k); L(78, 20, 82, 34, k); L(30, 34, 38, 20, k); L(52, 28, 60, 14, k); c.triangle(x + 41 * s, y + 50 * s, x + 41 * s, y + 74 * s, x + 61 * s, y + 62 * s, k); }
    else if (which == 1) { Color q = k; q.a *= .55f; L(22, 14, 22, 24, q); L(24, 12, 82, 12, q); L(84, 14, 84, 52, q); B(12, 30, 62, 46, k); c.triangle(x + 35 * s, y + 42 * s, x + 35 * s, y + 64 * s, x + 53 * s, y + 53 * s, k); L(24, 88, 62, 88, k); }
    else if (which == 3) { c.border({ x + 14 * s, y + 14 * s, 50 * s, 50 * s }, 25 * s, 7 * s, k); L(60, 60, 82, 82, k); }
    else if (which == 4) { B(12, 18, 72, 64, k); L(12, 38, 84, 38, k); L(30, 8, 30, 22, k); L(66, 8, 66, 22, k); L(28, 56, 44, 56, k); L(54, 56, 68, 56, k); L(28, 70, 56, 70, k); }
    else { B(10, 28, 76, 48, k); L(34, 88, 62, 88, k); L(38, 10, 48, 24, k); L(58, 10, 48, 24, k); c.box({ x + 68 * s, y + 36 * s, 8 * s, 8 * s }, 4 * s, k); }
}
}
static void gear(Canvas& c, float x, float y, Color k) { for (int i = 0; i < 8; i++) { float a = (float)i * .7853982f; c.line(x + std::cos(a) * 11, y + std::sin(a) * 11, x + std::cos(a) * 15, y + std::sin(a) * 15, 5, k); } c.border({ x - 12, y - 12, 24, 24 }, 12, 5, k); }
std::string App::t(const char* k) const { auto l = TEXTS.find(lang); return (l == TEXTS.end() ? TEXTS.at("en") : l->second).at(k); }
void App::setLanguage(const std::string& c) { if (rtl() != (c == "ar")) behindKey.clear(); lang = c; }
void App::setLibrary(Library l) { lib = std::move(l); index(); pickGroup(0); }
void App::index() {
    liveAt++;
    groups.clear(); std::vector<int> fav; for (int i = 0; i < (int)lib.live.size(); i++) if (liked.count(lib.live[i].url) && !liveFilter.locked(lib.live[i].group)) fav.push_back(i);
    if (!fav.empty()) groups.push_back("\x01"); for (auto& g : lib.liveGroups()) if (liveFilter.keep(g)) groups.push_back(g);
    inGroup.assign(groups.size(), {}); std::unordered_map<std::string, int> at; for (int i = 0; i < (int)groups.size(); i++) at[groups[i]] = i;
    for (int i = 0; i < (int)lib.live.size(); i++) if (auto g = at.find(lib.live[i].group); g != at.end()) inGroup[g->second].push_back(i);
    if (!fav.empty()) inGroup[0] = fav;
    foldLive.clear();
}
void App::setFilter(GroupFilter live, GroupFilter films) { bool a = !(live == liveFilter), b = !(films == filmFilter); liveFilter = std::move(live); filmFilter = std::move(films); if (a) { index(); pickGroup(0); pick = 0; } if (b) refresh(); }
bool App::openChannel(const std::string& url, Play& out) { for (int g = 0; g < (int)groups.size(); g++) for (int i = 0; i < (int)inGroup[g].size(); i++) if (lib.live[inGroup[g][i]].url == url) { open(Live); group = g; chan = i; chanRow = std::max(0, i / COLS - 1); out = livePlay(); return true; } return false; }
const App::Hit* App::at(float x, float y) const { if (rtl()) x = 1920 - x; for (auto i = hits.rbegin(); i != hits.rend(); ++i) if (x >= i->r.x && x < i->r.x + i->r.w && y >= i->r.y && y < i->r.y + i->r.h) return &*i; return nullptr; }
bool App::point(float x, float y) {
    auto* h = at(x, y); if (!h) return false; bool rail = onRail; if (h->kind != HRail) onRail = false; if (rail && !onRail) return true; int a = h->a, b = h->b; auto set = [](int& v, int n) { bool c = v != n; v = n; return c; };
    switch (h->kind) {
        case HMenu: return set(menuAt, a);
        case HRail: { bool c = !onRail; if (a < RAILS) { onRail = railMouse = true; return set(railAt, a) || c; } return false; }
        case HKey: { bool c = onFound; onFound = false; return set(keyAt, a) || c; }
        case HCast: { bool c = !onCast; onCast = true; onEpisodes = onSeasons = false; return set(castAt, a) || c; }
        case HPin: return set(pinAt, a);
        case HOwn: return set(demoAt, a);
        case HChan: { bool c = onGroups; onGroups = false; return set(chan, a) || c; }
        case HPick: return set(pick, a);
        case HTile: if (scr == Search) { bool c = !onFound; onFound = true; return a == foundRow ? set(found[a].focus, b) || c : c; } if (scr == People) return a == rolesRow && set(roles[a].focus, b); return a == row && set(rows[row].focus, b);
        case HButton: { bool c = onEpisodes || onCast || onSeasons; onEpisodes = onCast = onSeasons = false; return set(button, a) || c; }
        case HEpisode: if (a >= epFirst + EPISODES) return false; { bool c = !onEpisodes; onEpisodes = true; onCast = onSeasons = false; return set(episode, a) || c; }
        case HSeason: { bool c = !onSeasons; onSeasons = true; onCast = onEpisodes = false; return c; }
        case HLine: { bool c = !onLines; onLines = true; return set(line, a) || c; }
        case HChoice: return set(choiceAt, a);
        default: return false;
    }
}
void App::click(float x, float y) {
    auto* p = at(x, y); if (!p) return; Hit h = *p; point(x, y);
    switch (h.kind) {
        case HMenu: case HChan: case HPick: case HButton: case HEpisode: case HLine: case HChoice: case HCast: case HKey: case HPin: case HOwn: key(Key::Ok); break;
        case HSeason: toSeason(h.a); break;
        case HProgram: guideAt = h.a; if (auto* l = svc.guide(inGroup[group][h.a], true); l && h.b < (int)l->size()) { auto& q = (*l)[h.b]; bool same = guideProgram() == &q; guideTime = q.start; if (same) key(Key::Ok); } break;
        case HGuideRow: guideAt = h.a; if (svc.play) { chan = h.a; svc.play(livePlay()); } break;
        case HTile: if (scr == Search) { foundRow = h.a; found[h.a].focus = h.b; } else if (scr == People) { rolesRow = h.a; roles[h.a].focus = h.b; } else { row = h.a; rows[row].focus = h.b; } key(Key::Ok); break;
        case HRail: onRail = false; if (h.a >= RAILS) scr = Menu; else go(h.a); break;
        case HCats: picking = !picking; pick = group; break;
        case HGroup: pickGroup(h.a); onGroups = false; break;
        case HSection: section = h.a; line = 0; onLines = false; break;
        case HLess: case HMore: line = h.a; onLines = true; if (onSetting) onSetting(sections[section].rows[line].id, h.kind == HLess ? -1 : 1); break;
        case HBack: key(Key::Back); break;
        default: break;
    }
}
void App::setFilms(std::vector<Movie> m, std::vector<Series> s) { lib.movies = std::move(m); lib.series = std::move(s); foldMovies.clear(); foldSeries.clear(); refresh(); }
std::string App::groupName(int g) const { return groups[g] == "\x01" ? t("favorites") : groups[g].empty() ? t("other") : groups[g]; }
void App::pickGroup(int g) { group = g; chan = chanRow = 0; }
void App::open(Screen s) { scr = s; if (s == Movies || s == Shows) { buildRows(s == Shows); row = 0; } if (s == Live) { onGroups = false; picking = false; } }
void App::refresh() {
    Screen now = scr == Options ? beforeOptions : scr; if (now != Movies && now != Shows) return;
    auto old = std::move(rows); std::string at = old.empty() ? "" : old[row].title; buildRows(now == Shows); row = std::min(row, std::max(0, (int)rows.size() - 1));      // the same place in the same row
    for (size_t i = 0, k = 0; i < rows.size(); i++) { for (size_t j = k; j < old.size(); j++) if (old[j].title == rows[i].title) { rows[i].focus = std::min(old[j].focus, (int)rows[i].tiles.size() - 1); rows[i].first = std::min(old[j].first, rows[i].focus); k = j + 1; break; } if (rows[i].title == at) row = (int)i; }
}

void App::buildRows(bool shows) {
    rows.clear();
    Row cw; cw.title = t("continue");
    std::vector<std::pair<long long, Tile>> going;
    if (shows) { for (int i = 0; i < (int)lib.series.size(); i++) { int n = history.nextEpisode(lib.series[i]); if (n >= 0 && !history.dismissed(lib.series[i]) && !filmFilter.locked(lib.series[i].group)) { Tile x; x.series = i; double p = history.progress(lib.series[i].episodes[n].id); x.progress = p < 1 ? (float)p : 0; going.push_back({ history.lastWatched(lib.series[i]), x }); } } }
    else for (int i = 0; i < (int)lib.movies.size(); i++) if (history.resumeAt(lib.movies[i].id) > 0 && !filmFilter.locked(lib.movies[i].group)) { Tile x; x.movie = i; x.progress = (float)history.progress(lib.movies[i].id); going.push_back({ i, x }); }
    std::stable_sort(going.begin(), going.end(), [](auto& a, auto& b) { return a.first > b.first; });
    for (auto& g : going) cw.tiles.push_back(g.second);
    std::unordered_map<std::string, bool> keep; auto kept = [&](const std::string& g) { auto e = keep.emplace(g, false); if (e.second) e.first->second = filmFilter.keep(g); return e.first->second; };
    if (!cw.tiles.empty()) rows.push_back(cw);
    { Row fr; fr.title = t("favorites"); std::unordered_map<std::string, int> order; int n = 0; for (auto& f : favorites) if (f.kind != Favorite::Channel) order[f.id] = n++; if (n) { std::vector<std::pair<int, Tile>> l; if (shows) { for (int i = 0; i < (int)lib.series.size(); i++) if (auto o = order.find(lib.series[i].id); o != order.end() && !filmFilter.locked(lib.series[i].group)) { Tile x; x.series = i; l.push_back({ o->second, x }); } } else for (int i = 0; i < (int)lib.movies.size(); i++) if (auto o = order.find(lib.movies[i].id); o != order.end() && !filmFilter.locked(lib.movies[i].group)) { Tile x; x.movie = i; l.push_back({ o->second, x }); }
        std::sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.first > b.first; }); for (auto& x : l) fr.tiles.push_back(x.second); if (!fr.tiles.empty()) rows.push_back(fr); } }
    {                                                                            // what the provider added last, newest first
        std::vector<std::pair<long long, int>> l; const int n = shows ? (int)lib.series.size() : (int)lib.movies.size();
        for (int i = 0; i < n; i++) { long long a = shows ? lib.series[i].added : lib.movies[i].added; if (a > 0 && kept(shows ? lib.series[i].group : lib.movies[i].group)) l.push_back({ -a, i }); }
        const size_t most = std::min<size_t>(40, l.size()); std::partial_sort(l.begin(), l.begin() + (long)most, l.end()); Row nr; nr.title = t("newest");
        std::set<std::string> had; for (size_t k = 0; k < most; k++) { Tile x; (shows ? x.series : x.movie) = l[k].second; if (had.insert(tileTitle(x)).second) nr.tiles.push_back(x); } if (nr.tiles.size() > 3) rows.push_back(nr);
    }
    const size_t first = rows.size(); std::map<std::string, size_t> at;
    auto add = [&](const std::string& g, Tile x) { auto e = at.emplace(g, rows.size()); if (e.second) { rows.emplace_back(); rows.back().title = g.empty() ? t("other") : g; } rows[e.first->second].tiles.push_back(x); };
    if (shows) { for (int i = 0; i < (int)lib.series.size(); i++) if (kept(lib.series[i].group)) { Tile x; x.series = i; add(lib.series[i].group, x); } }
    else for (int i = 0; i < (int)lib.movies.size(); i++) if (kept(lib.movies[i].group)) { Tile x; x.movie = i; add(lib.movies[i].group, x); }
    auto when = [&](const Tile& x) { return shows ? lib.series[x.series].added : lib.movies[x.movie].added; };
    for (size_t i = first; i < rows.size(); i++) std::stable_sort(rows[i].tiles.begin(), rows[i].tiles.end(), [&](auto& a, auto& b) { return when(a) > when(b); });
}
const std::string& App::tileTitle(const Tile& x) const { static const std::string none; return x.channel >= 0 ? lib.live[x.channel].name : x.movie >= 0 ? lib.movies[x.movie].title : x.series >= 0 ? lib.series[x.series].title : none; }
std::string App::focusedTitle() const {
    if (scr == Live && !groups.empty() && chan < (int)inGroup[group].size()) return picking ? groupName(pick) : lib.live[inGroup[group][chan]].name;
    if (scr == Search) return onFound && !found.empty() ? tileTitle(found[foundRow].tiles[found[foundRow].focus]) : query; if (scr == People && !roles.empty()) return tileTitle(roles[rolesRow].tiles[roles[rolesRow].focus]); if (scr == Guide) { if (picking) return groupName(pick); auto* p = guideProgram(); return p ? p->title : ""; }
    if (scr == Details) return tileTitle(cur);
    if ((scr == Movies || scr == Shows) && !rows.empty()) return tileTitle(rows[row].tiles[rows[row].focus]);
    return "";
}
void App::openDetails(Tile x, Screen from) {
    cur = x; back = from; scr = Details; button = 0; onEpisodes = onCast = onSeasons = false; castAt = 0; episode = epFirst = 0;
    if (x.series >= 0) {
        Series& s = lib.series[x.series];
        if (!s.loaded && svc.episodes) svc.episodes(s);
        episode = std::max(0, history.nextEpisode(s));
    }
}
Play App::livePlay() const { auto& c = lib.live[inGroup[group][chan]]; return { c.url, c.name, c.url, 0, true, groupName(group), c.logo, "", "", 0, -1, 0, "", {} }; }
Play App::episodePlay(bool start) const { auto& s = lib.series[cur.series]; auto& e = s.episodes[episode]; std::string name = episodeName(e.title, s.title); return { e.id, s.title, e.url, start ? 0 : history.resumeAt(e.id), false, "S" + std::to_string(e.season) + " E" + std::to_string(e.number) + (name.empty() ? "" : " · " + name), "", s.title, s.id, s.year, e.season, e.number, "", {} }; }
void App::playCurrent(bool start) {
    if (!svc.play) return;
    if (cur.movie >= 0) { auto& m = lib.movies[cur.movie]; svc.play({ m.id, m.title, m.url, start ? 0 : history.resumeAt(m.id), false, m.year ? std::to_string(m.year) : "", "", m.title, "", m.year, -1, 0, "", {} }); }
    else if (cur.series >= 0 && episode < (int)lib.series[cur.series].episodes.size()) svc.play(episodePlay(start));
}
bool App::zap(int step, Play& out) {
    if (scr != Live || groups.empty() || inGroup[group].empty()) return false;
    int n = (int)inGroup[group].size(); chan = ((chan + step) % n + n) % n; chanRow = std::clamp(chanRow, chan / COLS - ROWS + 1, chan / COLS); out = livePlay(); return true;
}
bool App::nextEpisode(Play& out) { return stepEpisode(1, out); }
bool App::stepEpisode(int step, Play& out) {
    if (scr != Details || cur.series < 0 || episode + step < 0 || episode + step >= (int)lib.series[cur.series].episodes.size()) return false;
    episode += step; out = episodePlay(false); return true;
}
bool App::afterThis(Play& out) const {
    if (scr != Details || cur.series < 0 || episode + 1 >= (int)lib.series[cur.series].episodes.size()) return false;
    auto& s = lib.series[cur.series]; auto& e = s.episodes[episode + 1]; std::string name = episodeName(e.title, s.title); out = {}; out.id = e.id; out.title = name; out.sub = "S" + std::to_string(e.season) + " E" + std::to_string(e.number); out.logo = e.still.empty() ? s.poster : e.still; return true;
}
bool App::openTitle(bool series, int i, bool start, int season, int number, Play& out) {
    Tile x; (series ? x.series : x.movie) = i; if (scr == Options) scr = beforeOptions; reviewsOpen = pinOpen = false; openDetails(x, scr == Details ? back : scr);
    if (!series) { auto& m = lib.movies[i]; out = { m.id, m.title, m.url, start ? 0 : history.resumeAt(m.id), false, m.year ? std::to_string(m.year) : "", "", m.title, "", m.year, -1, 0, "", {} }; return true; }
    auto& e = lib.series[i].episodes; if (season >= 0 || number > 0) { int at = -1; for (int k = 0; k < (int)e.size() && at < 0; k++) if ((season < 0 || e[k].season == season) && (number <= 0 || e[k].number == number) && (season >= 0 || e[k].season > 0)) at = k; if (at < 0) return false; episode = at; }
    if (episode >= (int)e.size()) return false; out = episodePlay(start); return true;
}
std::vector<int> App::channels() const { std::vector<int> l; for (int i = 0; i < (int)lib.live.size(); i++) if (liveFilter.keep(lib.live[i].group)) l.push_back(i); return l; }

void App::openOptions() { if (scr != Options) beforeOptions = scr; scr = Options; section = line = 0; onLines = false; }
void App::keyOptions(Key k) {
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0;
    if (card.on) { if (k == Key::Back || k == Key::Ok) { card.on = false; if (onCardClosed) onCardClosed(); } return; }
    if (!choices.empty()) {
        choiceAt = std::clamp(choiceAt + (k == Key::PageDown ? 8 : k == Key::PageUp ? -8 : dy), 0, (int)choices.size() - 1);
        if (k == Key::Back) { bool many = !ticked.empty(); choices.clear(); if (many && onChoice) onChoice(choiceId, -1); }
        else if (k == Key::Ok && !ticked.empty()) { ticked[choiceAt] = !ticked[choiceAt]; if (onChoice) onChoice(choiceId, choiceAt); }
        else if (k == Key::Ok) { choices.clear(); if (onChoice) onChoice(choiceId, choiceAt); }
        return;
    }
    if (sections.empty()) { if (k == Key::Back) scr = beforeOptions; return; }
    auto& rows = sections[section].rows; auto info = [&](int i) { return i < 0 || i >= (int)rows.size() || rows[i].kind == Setting::Info; }; line = std::clamp(line, 0, std::max(0, (int)rows.size() - 1));
    if (!onLines) {
        if (k == Key::Back) { scr = beforeOptions; refresh(); }
        else if (dy) { section = std::clamp(section + dy, 0, (int)sections.size() - 1); line = 0; }
        else if (dx > 0 || k == Key::Ok) { for (int i = 0; i < (int)rows.size() && !onLines; i++) if (!info(i)) { onLines = true; line = i; } }
        return;
    }
    if (k == Key::Back) onLines = false;
    else if (dy) { if (!info(line + dy)) line += dy; }
    else if (dx && !info(line) && rows[line].kind == Setting::Cycle) { if (onSetting) onSetting(rows[line].id, dx); }
    else if (dx < 0) onLines = false;
    else if (k == Key::Ok && onSetting) onSetting(rows[line].id, 0);
}
void App::key(Key k) {
    if (rtl()) k = k == Key::Left ? Key::Right : k == Key::Right ? Key::Left : k;
    if (letter.on) { if (k == Key::Back || k == Key::Ok) { letter = {}; if (onLetterClosed) onLetterClosed(); } return; }
    if (wall.on) { if (k == Key::Back) quit = true; else if (k == Key::Ok && onWallCheck) onWallCheck(); return; }
    if (demoAsk) {
        if (k == Key::Left || k == Key::Right) demoAt = k == Key::Right; else if (k == Key::Back) demoAsk = false;
        else if (k == Key::Ok) { demoAsk = false; if (!demoAt) { scr = Menu; onRail = picking = reviewsOpen = false; addOwn = true; menuAt = 0; } }
        return;
    }
    if (pinOpen) { keyPin(k); return; }
    if (scr == Options) { keyOptions(k); return; }
    if (reviewsOpen) { int d = k == Key::Down || k == Key::Right ? 1 : k == Key::Up || k == Key::Left ? -1 : 0; if (k == Key::Back || k == Key::Ok) reviewsOpen = false; else reviewAt = std::clamp(reviewAt + d, 0, std::max(0, (int)reviews.size() - 1)); return; }
    if (k == Key::Settings) { picking = false; openOptions(); return; }
    if (keyRail(k)) return;
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0;
    switch (scr) {
        case Menu:
            if (welcoming()) { if (k == Key::Back) { if (addOwn) { addOwn = false; menuAt = 0; } else quit = true; } else if (dy) menuAt = dy < 0 ? 3 : 0; else if (k == Key::Ok) { if (menuAt == 3) openOptions(); else if (addOwn) { addOwn = false; menuAt = 0; } else startDemo(); } return; }
            if (menuAt == 4) { if (k == Key::Back) quit = true; else if (k == Key::Ok) { addOwn = true; menuAt = 0; } else if (dy < 0 || dx) menuAt = dx > 0 ? 2 : 0; return; }
            if (menuAt == 3) { if (k == Key::Back) quit = true; else if (k == Key::Ok) openOptions(); else if (dy > 0 || dx) menuAt = dx < 0 ? 1 : 2; return; }
            if (dy < 0) menuAt = 3;
            else if (dy > 0 && demoOn && setupStatus.empty()) menuAt = 4;
            else if (dx) menuAt = std::clamp(menuAt + dx, 0, 2);
            else if (k == Key::Back) quit = true;
            else if (k == Key::Ok && menuAt < 3 && (!lib.live.empty() || !lib.movies.empty() || !lib.series.empty())) open(menuAt == 0 ? Movies : menuAt == 1 ? Shows : Live);
            else if (k == Key::Ok && noList) { lookAround = false; menuAt = 0; }          // nothing to open yet: how to set it up
            return;
        case Live: {
            if (k == Key::Back) { if (picking) picking = false; else scr = Menu; return; }
            if (groups.empty()) return;
            if (keyPicking(k)) return;
            if (k == Key::Categories) { picking = true; pick = group; return; }
            auto& list = inGroup[group]; int n = (int)list.size();
            if (onGroups) {
                if (dx) { int g = std::clamp(group + dx, 0, (int)groups.size() - 1); if (g != group) pickGroup(g); }
                else if (dy < 0 || k == Key::Ok) onGroups = false;
                else if (dy > 0) { picking = true; pick = group; }
                return;
            }
            if (k == Key::Favorite) { Tile x; x.channel = list[chan]; toggleFavorite(x); return; }
            if (k == Key::Ok) { if (svc.play) svc.play(livePlay()); }
            else if (dx) chan = std::clamp(chan + dx, 0, n - 1);
            else if (dy > 0 && chan / COLS == (n - 1) / COLS) onGroups = true;
            else if (dy) chan = std::clamp(chan + dy * COLS, chan % COLS, n - 1);
            else if (k == Key::PageDown) chan = std::min(chan + COLS * ROWS, n - 1);
            else if (k == Key::PageUp) chan = std::max(chan - COLS * ROWS, 0);
            chanRow = std::clamp(chanRow, chan / COLS - ROWS + 1, chan / COLS);
            return;
        }
        case Movies: case Shows: {
            if (k == Key::Back) { scr = Menu; return; }
            if (rows.empty()) return;
            row = std::clamp(row + dy, 0, (int)rows.size() - 1);
            Row& r = rows[row]; int n = (int)r.tiles.size();
            int step = k == Key::PageDown ? TILES - 1 : k == Key::PageUp ? 1 - TILES : dx;
            r.focus = std::clamp(r.focus + step, 0, n - 1);
            r.first = std::clamp(r.first, std::max(0, r.focus - TILES + 2), r.focus);
            if (k == Key::Favorite) { toggleFavorite(r.tiles[r.focus]); return; }
            if (k == Key::Ok) openDetails(r.tiles[r.focus], scr);
            return;
        }
        case Details: {
            if (k == Key::Back) { scr = back; refresh(); return; }
            if (k == Key::Favorite) { toggleFavorite(cur); return; }
            int eps = cur.series >= 0 ? (int)lib.series[cur.series].episodes.size() : 0; bool show = cur.series >= 0; auto* d = svc.details ? svc.details(show, show ? cur.series : cur.movie, true) : nullptr; int people = d ? std::min(show ? 5 : 8, (int)d->cast.size()) : 0;
            auto all = show ? seasons() : std::vector<int>(); bool many = all.size() > 1;
            if (many && (k == Key::PageUp || k == Key::PageDown)) { stepSeason(k == Key::PageUp ? -1 : 1); return; }
            if (onSeasons) {
                if (dx) stepSeason(dx); else if (dy < 0) onSeasons = false; else if (dy > 0 || k == Key::Ok) { onSeasons = false; onEpisodes = true; }
                return;
            }
            if (onEpisodes) {
                if (dx) { episode = std::clamp(episode + dx, 0, eps - 1); }
                else if (dy < 0) { onEpisodes = false; onSeasons = many; }
                else if (k == Key::Ok) playCurrent(false);
                return;
            }
            if (onCast && castAt < people) {
                if (dx < 0 && !castAt && show) onCast = false; else if (dx) castAt = std::clamp(castAt + dx, 0, people - 1); else if (dy == (show ? 1 : -1)) onCast = false;
                else if (k == Key::Ok && onPerson && !d->cast[castAt].id.empty()) { personOf = cur; personBack = back; personName = d->cast[castAt].name; onPerson(d->cast[castAt].id, personName); }
                return;
            }
            onCast = false; auto b = buttons(); int n = (int)b.size();
            if (dx > 0 && button == n - 1 && show && people) { onCast = true; castAt = 0; }
            else if (dx) button = std::clamp(button + dx, 0, n - 1);
            else if (dy < 0 && show && people) { onCast = true; castAt = std::min(castAt, people - 1); }
            else if (dy > 0 && eps) (many ? onSeasons : onEpisodes) = true;
            else if (dy > 0 && people) { onCast = true; castAt = std::min(castAt, people - 1); }
            else if (k == Key::Ok) switch (b[std::min(button, n - 1)].first) {
                case 0: playCurrent(false); break; case 1: playCurrent(true); break; case 2: toggleFavorite(cur); break;
                case 3: reviews.clear(); reviewAt = 0; reviewsOpen = reviewsBusy = true; if (onReviews) onReviews(show, show ? cur.series : cur.movie); break;
                case 4: if (cur.movie >= 0) history.forget(lib.movies[cur.movie].id); else { auto& s = lib.series[cur.series]; history.forget("show:" + s.id); for (auto& e : s.episodes) history.stopAt(e.id); history.dismiss(s.id); } button = 0; if (onForget) onForget(tileTitle(cur)); break; }
            return;
        }
        case Search: keySearch(k); return;
        case Guide: keyGuide(k); return;
        case People: keyPeople(k); return;
        case Options: return;
    }
}

void App::background(Canvas& c, const Tile* x, bool page) {
    std::shared_ptr<Image> im; std::string key = "-"; bool wide = false;
    if (x) {
        auto* d = svc.details ? svc.details(x->series >= 0, x->series >= 0 ? x->series : x->movie, page) : nullptr; const std::string& poster = x->movie >= 0 ? lib.movies[x->movie].poster : lib.series[x->series].poster;
        if (d && !d->backdrop.empty() && svc.wide) { im = svc.wide(d->backdrop); if (im) { key = d->backdrop; wide = im->w > im->h * 1.2f; } }
        if (!im && !poster.empty() && svc.image) { im = svc.image(poster); if (im) key = poster; }
        if (im) key += page ? "|p" : "|h";
    }
    if (key == behindKey) { c.put(behind); return; }
    c.clear(rgb(0x0F0C0B)); c.glow(1560, 40, 900, rgb(0xE8772E, im ? .20f : .42f)); c.glow(150, 1080, 620, rgb(0xE8772E, .10f));
    if (im && page) c.backdrop(*im, { 620, 0, 1300, 1080 }, x->series >= 0 ? .45f : .35f, true); else if (im) c.backdrop(*im, wide ? Rect{ 740, 0, 1180, 664 } : Rect{ 1240, 0, 680, 660 }, .72f, false);
    behindKey = key; c.keep(behind);
}
void App::clock(Canvas& c, float right) {
    if (demoOn && scr != Menu && scr != Options) drawDemoPill(c, clockOn ? right - 150 : right);
    if (!clockOn) return;
    std::time_t n = (std::time_t)((svc.now ? svc.now() : 0) + clockHours * 3600); std::tm tm{}; gmtime_r(&n, &tm);
    char b[8]; std::snprintf(b, sizeof b, "%02d:%02d", tm.tm_hour, tm.tm_min);
    c.text(right - c.measure(b, 40, Fonts::SemiBold), 68, b, 40, Fonts::SemiBold, WHITE);
}
void App::drawRail(Canvas& c) {
    c.box({ 0, 0, RAIL, 1080 }, 0, rgb(0x0B0908, .75f)); c.box({ RAIL - 1, 0, 1, 1080 }, 0, rgb(0xFFFFFF, .08f));
    hit({ 40, 40, 72, 72 }, HRail, 9); c.box({ 40, 40, 72, 72 }, 20, rgb(0x6B3A1C), rgb(0x1A1210)); c.triangle(67, 62, 67, 90, 90, 76, WHITE);
    int on = scr == Search ? 0 : scr == Live ? 3 : scr == Guide ? 4 : (scr == Shows || (scr == Details && back == Shows)) ? 2 : 1;
    const char* names[RAILS] = { "search", "movies", "series", "live", "guide", "settings" }; const int pics[RAILS] = { 3, 0, 1, 2, 4, 5 };
    for (int i = 0; i < RAILS; i++) {
        float y = 150 + i * 108.f; bool f = onRail && i == railAt, a = i == on; hit({ 20, y, 112, 94 }, HRail, i); Color k = f ? DARK : a ? WHITE : SOFT;
        if (f) { c.shadow({ 20, y, 112, 94 }, 18, 20, rgb(0xE8772E, .5f)); c.box({ 20, y, 112, 94 }, 18, ACCENT); } else if (a) { c.box({ 20, y, 112, 94 }, 18, rgb(0xFF9A4D, .30f)); c.border({ 20, y, 112, 94 }, 18, 2, rgb(0xFFB27A, .6f)); }
        if (pics[i] == 5) gear(c, 76, y + 34, k); else icon(c, pics[i], 57, y + 14, .4f, k);
        std::string n = t(names[i]); int size = c.measure(n, 18, Fonts::SemiBold) > 104 ? 15 : 18;
        c.text(76 - std::min(104.f, c.measure(n, size, Fonts::SemiBold)) / 2, y + 78, n, size, Fonts::SemiBold, k, 108);
    }
}
void App::drawTop(Canvas& c) {
    c.box({ 120, 44, 84, 84 }, 24, rgb(0x7A4320), rgb(0x1A1210)); c.triangle(151, 69, 151, 103, 180, 86, WHITE);
    float x = 230 + c.measure("Ultimate ", 48, Fonts::ExtraBold); Rect name{ 230, 60, x - 230 + c.measure("IPTV", 48, Fonts::ExtraBold), 60 }; c.asIs(&name); c.text(230, 104, "Ultimate ", 48, Fonts::ExtraBold, WHITE); c.text(x, 104, "IPTV", 48, Fonts::ExtraBold, ACCENT); c.asIs(nullptr);
    clock(c, 1800);
    { std::string n = t("settings"); float w = c.measure(n, 28, Fonts::SemiBold) + 112; Rect b{ 1660 - w, 30, w, 64 }; bool f = menuAt == 3; hit(b, HMenu, 3); if (f) c.shadow(b, 32, 26, rgb(0xE8772E, .5f)); c.box(b, 32, f ? ACCENT : rgb(0xFFFFFF, .09f)); c.border(b, 32, 2, rgb(0xFFFFFF, f ? 0.f : .16f)); gear(c, b.x + 46, b.y + 32, f ? DARK : WHITE); c.text(b.x + 78, b.y + 42, n, 28, Fonts::SemiBold, f ? DARK : WHITE); }
}
// The first start. In the language of the console; for the languages see systemLanguage() in main.cpp.
static const struct { const char *lang, *title, *sub, *step[3], *more[3], *know, *info, *scan, *wait, *look; } WELCOME[] = {
    { "en", "Welcome! Set up your own playlist", "Three steps and you are watching on your PlayStation.", { "Get the details from your IPTV provider", "Scan the QR code with your phone", "Fill in your details" },
      { "An M3U link, or a server with a user name and password", "No typing on your PlayStation", "Your channels, movies and series appear here by themselves" },
      "Good to know", "We only supply the app. There are no channels, movies or series in it, except a small demo with free movies. You get your own playlist from an IPTV provider of your choice.", "Scan with your phone", "Connecting to the internet…", "Look around with the demo" },
    { "nl", "Welkom! Stel je eigen lijst in", "In drie stappen kijk je op je PlayStation.", { "Pak de gegevens van je IPTV-aanbieder", "Scan de QR-code met je telefoon", "Vul je gegevens in" },
      { "Een M3U-link, of een server met gebruikersnaam en wachtwoord", "Typen op je PlayStation hoeft niet", "Je zenders, films en series verschijnen hier vanzelf" },
      "Goed om te weten", "Wij leveren alleen de app. Er zitten geen zenders, films of series bij, behalve een kleine demo met vrije films. Je eigen lijst krijg je van een IPTV-aanbieder die je zelf kiest.", "Scan met je telefoon", "Verbinden met internet…", "Kijk rond met de demo" },
    { "de", "Willkommen! Richte deine eigene Playlist ein", "In drei Schritten schaust du auf deiner PlayStation.", { "Halte die Daten deines IPTV-Anbieters bereit", "Scanne den QR-Code mit dem Handy", "Trage deine Daten ein" },
      { "Ein M3U-Link oder ein Server mit Benutzername und Passwort", "Tippen auf der PlayStation ist nicht nötig", "Deine Sender, Filme und Serien erscheinen hier von selbst" },
      "Gut zu wissen", "Wir liefern nur die App. Sender, Filme und Serien sind nicht enthalten, außer einer kleinen Demo mit freien Filmen. Deine Playlist bekommst du von einem IPTV-Anbieter deiner Wahl.", "Mit dem Handy scannen", "Verbindung zum Internet…", "Demo ansehen" },
    { "fr", "Bienvenue ! Configure ta propre liste", "Trois étapes et tu regardes sur ta PlayStation.", { "Prépare les données de ton fournisseur IPTV", "Scanne le QR code avec ton téléphone", "Saisis tes données" },
      { "Un lien M3U, ou un serveur avec nom d’utilisateur et mot de passe", "Rien à taper sur ta PlayStation", "Tes chaînes, films et séries apparaissent ici tout seuls" },
      "Bon à savoir", "Nous fournissons seulement l’app. Elle ne contient ni chaînes, ni films, ni séries, sauf une petite démo avec des films libres. Ta liste vient d’un fournisseur IPTV de ton choix.", "Scanne avec ton téléphone", "Connexion à Internet…", "Découvrir la démo" },
    { "es", "¡Hola! Configura tu propia lista", "En tres pasos ya estás viendo en tu PlayStation.", { "Ten a mano los datos de tu proveedor de IPTV", "Escanea el código QR con el móvil", "Rellena tus datos" },
      { "Un enlace M3U, o un servidor con usuario y contraseña", "No hace falta escribir en la PlayStation", "Tus canales, películas y series aparecen aquí solos" },
      "Conviene saber", "Solo ofrecemos la app. No incluye canales, películas ni series, salvo una pequeña demo con películas libres. Tu lista la obtienes de un proveedor de IPTV que tú eliges.", "Escanea con el móvil", "Conectando a internet…", "Ver la demo" },
    { "pt", "Boas-vindas! Configure a sua própria lista", "Três passos e você já assiste no PlayStation.", { "Tenha em mãos os dados do seu provedor de IPTV", "Escaneie o QR code com o celular", "Preencha os seus dados" },
      { "Um link M3U, ou um servidor com usuário e senha", "Não é preciso digitar no PlayStation", "Os seus canais, filmes e séries aparecem aqui sozinhos" },
      "Bom saber", "Nós fornecemos só o app. Ele não inclui canais, filmes nem séries, exceto uma pequena demonstração com filmes livres. A sua lista vem de um provedor de IPTV que você escolhe.", "Escaneie com o celular", "Conectando à internet…", "Ver a demonstração" },
    { "tr", "Hoş geldiniz! Kendi listenizi ayarlayın", "Üç adımda PlayStation’ınızda izlemeye başlayın.", { "IPTV sağlayıcınızın bilgilerini hazırlayın", "QR kodunu telefonunuzla tarayın", "Bilgilerinizi girin" },
      { "Bir M3U bağlantısı ya da kullanıcı adı ve parolayla sunucu", "PlayStation’da yazmanız gerekmez", "Kanallarınız, filmleriniz ve dizileriniz burada kendiliğinden görünür" },
      "Bilmeniz iyi olur", "Biz yalnızca uygulamayı sağlıyoruz. Özgür filmlerden oluşan küçük bir demo dışında içinde kanal, film ya da dizi yoktur. Listenizi kendi seçtiğiniz bir IPTV sağlayıcısından alırsınız.", "Telefonunuzla tarayın", "İnternete bağlanılıyor…", "Demoya göz at" },
    { "ar", "مرحبًا! أعدّ قائمتك الخاصة", "ثلاث خطوات وتبدأ المشاهدة على PlayStation.", { "جهّز بيانات مزوّد IPTV الخاص بك", "امسح رمز QR بهاتفك", "أدخل بياناتك" },
      { "رابط M3U، أو خادم مع اسم مستخدم وكلمة مرور", "لا حاجة للكتابة على PlayStation", "تظهر قنواتك وأفلامك ومسلسلاتك هنا تلقائيًا" },
      "من الجيد أن تعرف", "نحن نوفّر التطبيق فقط. لا يحتوي على قنوات أو أفلام أو مسلسلات، باستثناء عرض تجريبي صغير بأفلام حرة. تحصل على قائمتك من مزوّد IPTV تختاره بنفسك.", "امسح بهاتفك", "جارٍ الاتصال بالإنترنت…", "شاهد العرض التجريبي" } };
// The demo: free short films of Blender Studio, from our own server.
static const struct { const char *lang, *free, *bar, *add, *pill, *title, *text, *stay; } DEMO[] = {
    { "en", "Free short films, no playlist needed", "You are watching an example with free movies", "+ Add your own playlist", "free movies", "It works like this with your own playlist too", "Scan the code with your phone and fill in your M3U link or server details. Then your free trial of 3 days starts.", "Stay in the demo" },
    { "nl", "Vrije korte films, geen lijst nodig", "Je kijkt naar een voorbeeld met vrije films", "+ Eigen lijst toevoegen", "vrije films", "Zo werkt het ook met je eigen lijst", "Scan de code met je telefoon en vul je M3U-link of servergegevens in. Dan begint je gratis proef van 3 dagen.", "Verder in de demo" },
    { "de", "Freie Kurzfilme, keine Playlist nötig", "Du siehst ein Beispiel mit freien Filmen", "+ Eigene Playlist hinzufügen", "freie Filme", "So geht es auch mit deiner eigenen Playlist", "Scanne den Code mit dem Handy und trage deinen M3U-Link oder deine Serverdaten ein. Dann beginnt deine kostenlose Testphase von 3 Tagen.", "In der Demo bleiben" },
    { "fr", "Courts métrages libres, sans liste", "Tu regardes un exemple avec des films libres", "+ Ajouter ta liste", "films libres", "Ça marche pareil avec ta propre liste", "Scanne le code avec ton téléphone et saisis ton lien M3U ou les données de ton serveur. Ton essai gratuit de 3 jours commence alors.", "Rester dans la démo" },
    { "es", "Cortos libres, sin necesidad de lista", "Estás viendo un ejemplo con películas libres", "+ Añadir tu lista", "películas libres", "Así funciona también con tu propia lista", "Escanea el código con el móvil y escribe tu enlace M3U o los datos de tu servidor. Entonces empieza tu prueba gratuita de 3 días.", "Seguir en la demo" },
    { "pt", "Curtas livres, sem precisar de lista", "Você está vendo um exemplo com filmes livres", "+ Adicionar a sua lista", "filmes livres", "É assim também com a sua própria lista", "Escaneie o código com o celular e preencha o seu link M3U ou os dados do servidor. Aí começa o seu teste grátis de 3 dias.", "Continuar na demonstração" },
    { "tr", "Özgür kısa filmler, liste gerekmez", "Özgür filmlerle bir örnek izliyorsunuz", "+ Kendi listeni ekle", "özgür filmler", "Kendi listenizle de böyle çalışır", "Kodu telefonunuzla tarayın ve M3U bağlantınızı ya da sunucu bilgilerinizi girin. 3 günlük ücretsiz denemeniz o zaman başlar.", "Demoda kal" },
    { "ar", "أفلام قصيرة حرة، دون حاجة إلى قائمة", "أنت تشاهد مثالًا بأفلام حرة", "+ أضف قائمتك", "أفلام حرة", "يعمل هكذا أيضًا مع قائمتك الخاصة", "امسح الرمز بهاتفك وأدخل رابط M3U أو بيانات الخادم. عندها تبدأ تجربتك المجانية لمدة 3 أيام.", "البقاء في العرض" } };
static const auto& demoText(const std::string& lang) { for (auto& x : DEMO) if (lang == x.lang) return x; return DEMO[0]; }
void App::drawDemoBar(Canvas& c) {
    auto& w = demoText(lang); Rect b{ 100, 876, 1720, 104 }; c.box(b, 30, rgb(0x26170F, .93f)); c.border(b, 30, 2, rgb(0x7A4A2E)); Rect tag{ 132, 906, 116, 44 }; c.box(tag, 12, ACCENT); c.text(tag.x + 58 - c.measure("DEMO", 25, Fonts::ExtraBold) / 2, tag.y + 31, "DEMO", 25, Fonts::ExtraBold, DARK);
    bool f = menuAt == 4; float bw = c.measure(w.add, 28, Fonts::SemiBold) + 68; Rect r{ b.x + b.w - bw - 20, b.y + 18, bw, 68 }; hit(r, HMenu, 4); if (f) c.shadow(r, 34, 28, rgb(0xE8772E, .55f)); c.box(r, 34, f ? ACCENT : rgb(0xFFFFFF, .12f)); c.border(r, 34, 2, rgb(0xFFFFFF, f ? 0.f : .25f)); c.text(r.x + 34, r.y + 44, w.add, 28, Fonts::SemiBold, f ? DARK : WHITE);
    c.text(276, b.y + 63, w.bar, 30, Fonts::Regular, WHITE, r.x - 300);
}
void App::drawDemoPill(Canvas& c, float right) {
    auto& w = demoText(lang); float a = c.measure("Demo", 25, Fonts::ExtraBold) + 8, n = a + c.measure(w.pill, 25, Fonts::Regular) + 48; Rect r{ right - n, 30, n, 52 };
    c.box(r, 26, rgb(0x1B1310, .93f)); c.border(r, 26, 2, ACCENT); c.text(r.x + 24, r.y + 35, "Demo", 25, Fonts::ExtraBold, ACCENT); c.text(r.x + 24 + a, r.y + 35, w.pill, 25, Fonts::Regular, WHITE);
}
void App::drawAskOwn(Canvas& c) {
    auto& w = demoText(lang); hits.clear(); hit({ 0, 0, 1920, 1080 }, HNothing); c.box({ 0, 0, 1920, 1080 }, 0, rgb(0, .68f)); Rect p{ 210, 250, 1500, 580 }; c.shadow(p, 40, 50, rgb(0, .8f)); c.box(p, 40, rgb(0x1D1713)); c.border(p, 40, 2, rgb(0x6E4C38));
    float y = p.y + 118, tw = 860; y += c.paragraph(p.x + 70, y, tw, w.title, 54, Fonts::ExtraBold, WHITE, 64, 2); y += c.paragraph(p.x + 70, y + 12, tw, w.text, 31, Fonts::Regular, SOFT, 45, 4); (void)y;
    std::string l[2] = { w.add + 2, w.stay }; float x = p.x + 70, by = p.y + p.h - 146;
    for (int i = 0; i < 2; i++) { bool f = demoAt == i; float bw = c.measure(l[i], 28, Fonts::ExtraBold) + 72; Rect r{ x, by, bw, 76 }; hit(r, HOwn, i); if (f) c.shadow(r, 38, 28, rgb(0xE8772E, .5f)); c.box(r, 38, f ? ACCENT : rgb(0xFFFFFF, .10f)); c.border(r, 38, 2, rgb(0xFFFFFF, f ? 0.f : .25f)); c.text(r.x + 36, r.y + 48, l[i], 28, Fonts::ExtraBold, f ? DARK : WHITE); x += bw + 20; }
    if (!setupAt.empty()) drawQr(c, setupAt, p.x + p.w - 480, p.y + 90, 400);
}
void App::drawWelcome(Canvas& c) {
    drawTop(c); const auto* w = &WELCOME[0]; for (auto& x : WELCOME) if (lang == x.lang) w = &x;
    int size = 66; while (size > 40 && c.measure(w->title, size, Fonts::ExtraBold) > 1120) size -= 2;
    c.text(120, 252, w->title, size, Fonts::ExtraBold, WHITE, 1130); c.text(120, 306, w->sub, 32, Fonts::Regular, SOFT, 1130);
    for (int i = 0; i < 3; i++) { float y = 356 + i * 112.f; std::string n = std::to_string(i + 1); c.box({ 120, y, 64, 64 }, 32, rgb(0xFF9A4D, .18f)); c.border({ 120, y, 64, 64 }, 32, 2, ACCENT); c.text(152 - c.measure(n, 30, Fonts::ExtraBold) / 2, y + 43, n, 30, Fonts::ExtraBold, ACCENT);
        c.text(214, y + 28, w->step[i], 34, Fonts::ExtraBold, WHITE, 1010); c.text(214, y + 67, w->more[i], 27, Fonts::Regular, SOFT, 1010); }
    Rect b{ 120, 712, 1100, 202 }; c.box(b, 28, rgb(0xFF9A4D, .10f)); c.border(b, 28, 2, rgb(0xFF9A4D, .55f)); c.text(b.x + 34, b.y + 54, w->know, 31, Fonts::ExtraBold, ACCENT); c.paragraph(b.x + 34, b.y + 98, b.w - 68, w->info, 28, Fonts::Regular, WHITE, 38, 3);
    if (!setupAt.empty()) drawQr(c, setupAt, 1300, 200, 500); else { c.box({ 1300, 200, 500, 500 }, 28, rgb(0xFFFFFF, .07f)); c.border({ 1300, 200, 500, 500 }, 28, 2, rgb(0xFFFFFF, .14f)); }
    std::string s = setupAt.empty() ? w->wait : setupAt.rfind("https", 0) == 0 ? w->scan : setupAt; c.text(1550 - std::min(500.f, c.measure(s, 32, Fonts::ExtraBold)) / 2, 758, s, 32, Fonts::ExtraBold, WHITE, 500);
    bool f = menuAt != 3; Rect r{ 1300, 838, 500, 76 }; hit(r, HMenu, 0); if (f) c.shadow(r, 38, 30, rgb(0xE8772E, .55f)); c.box(r, 38, f ? ACCENT : rgb(0xFFFFFF, .09f)); c.border(r, 38, 2, rgb(0xFFFFFF, f ? 0.f : .16f)); std::string l = addOwn ? demoText(lang).stay : w->look; int z = 32; while (z > 22 && c.measure(l, z, Fonts::ExtraBold) > 450) z--; c.text(1550 - c.measure(l, z, Fonts::ExtraBold) / 2, 887, l, z, Fonts::ExtraBold, f ? DARK : WHITE, 460);
    { std::string n = demoText(lang).free; c.text(1550 - std::min(500.f, c.measure(n, 25, Fonts::Regular)) / 2, 954, n, 25, Fonts::Regular, SOFT, 500); }
    if (!licenseA.empty()) { float x = c.text(120, 1030, licenseA, 24, Fonts::SemiBold, SOFT); c.text(138 + x, 1030, licenseB, 24, Fonts::Regular, rgb(0x8F857C)); }
}
void App::drawMenu(Canvas& c) {
    if (welcoming()) return drawWelcome(c);
    drawTop(c);
    const char* names[3] = { "movies", "series", "live" };
    for (int i = 0; i < 3; i++) {
        bool f = i == menuAt; Rect r{ 120 + i * 580.f, 290, 520, 500 }; hit(r, HMenu, i);
        if (f) { r = { r.x - 20, r.y - 20, r.w + 40, r.h + 40 }; c.shadow(r, 44, 46, rgb(0xE8772E, .55f)); c.box(r, 44, rgb(0x1A1310)); }
        c.box(r, 44, rgb(0xFFFFFF, f ? .22f : .13f), rgb(0xFFFFFF, f ? .10f : .04f));
        c.glowIn(r, 44, r.x + r.w - 110, r.y + 70, 250, rgb(0xFF9A4D, f ? .42f : .20f));
        c.border(r, 44, f ? 5.f : 2.f, f ? ACCENT : rgb(0xFFFFFF, .14f));
        Color k = WHITE; k.a = f ? 1 : .85f;
        icon(c, i, r.x + 46, r.y + 60, f ? 1.35f : 1.2f, k);
        c.text(r.x + 50, r.y + r.h - 60, t(names[i]), f ? 74 : 68, Fonts::ExtraBold, k, r.w - 80);
    }
    if (!licenseA.empty()) { float w = c.text(120, 1030, licenseA, 24, Fonts::SemiBold, SOFT); c.text(120 + w + 18, 1030, licenseB, 24, Fonts::Regular, rgb(0x8F857C)); }
    if (demoOn && setupStatus.empty()) { drawDemoBar(c); return; }
    if (setupStatus.empty() && setupAt.empty()) return;
    c.text(120, 908, setupStatus, 28, Fonts::SemiBold, WHITE, 1680);
    if (!setupAt.empty()) drawQr(c, setupAt, 1590, 822, 210);
    if (setupAt.rfind("https", 0) == 0) c.text(120, 962, t("scan"), 32, Fonts::SemiBold, WHITE);
    else if (!setupAt.empty()) { float w = c.text(120, 962, t("setup") + "  ", 30, Fonts::Regular, SOFT); c.text(120 + w, 962, setupAt, 34, Fonts::ExtraBold, ACCENT); }
}
float App::drawCats(Canvas& c) {
    std::string label = t("cats"); float bw = c.measure(label, 27, Fonts::SemiBold) + 86;
    Rect b{ 190, 16, bw, 54 }; hit(b, HCats); c.box(b, 27, rgb(0xFFFFFF, .07f)); c.border(b, 27, 2, picking ? ACCENT : rgb(0xFFFFFF, .14f));
    c.text(b.x + 26, 53, label, 27, Fonts::SemiBold, WHITE); float ax = b.x + bw - 36;
    if (picking) c.triangle(ax - 8, 48, ax + 8, 48, ax, 38, WHITE); else c.triangle(ax - 8, 38, ax + 8, 38, ax, 48, WHITE);
    return b.x + bw + 34 + c.text(b.x + bw + 34, 54, groupName(group), 34, Fonts::ExtraBold, WHITE, 1000);
}
bool App::keyPicking(Key k) {
    if (!picking) return false;
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0, n = pick + dx + dy * PICK_COLS, last = (int)groups.size() - 1;
    if (k == Key::Back || k == Key::Categories) picking = false;
    else if (k == Key::Ok) { if (pick != group) { pickGroup(pick); guideAt = guideFirst = 0; } picking = false; onGroups = false; }
    else if (n >= 0 && (!dx || n / PICK_COLS == pick / PICK_COLS)) pick = std::min(n, last);
    return true;
}
void App::drawLive(Canvas& c) {
    drawRail(c); clock(c, 1880);
    if (groups.empty()) { c.text(LEFT, 200, t("empty"), 34, Fonts::Regular, SOFT); return; }
    drawCats(c);
    auto& list = inGroup[group];
    for (int i = chanRow * COLS; i < std::min((int)list.size(), (chanRow + ROWS) * COLS); i++) {
        auto& ch = lib.live[list[i]]; bool f = i == chan && !onGroups && !picking && !onRail;
        Rect r{ 190 + (i % COLS) * 284.f, 110 + (i / COLS - chanRow) * 284.f, 272, 272 }; hit(r, HChan, i);
        if (f) c.shadow(r, 22, 26, rgb(0xE8772E, .5f));
        c.box(r, 22, rgb(f ? 0x4A2C1A : 0x2A2523), rgb(f ? 0x2A1A12 : 0x171413)); c.border(r, 22, f ? 5.f : 1.f, f ? ACCENT : rgb(0xFFFFFF, .10f));
        c.text(r.x + 16, r.y + 32, std::to_string(list[i] + 1), 19, Fonts::SemiBold, SOFT);
        if (liked.count(ch.url)) heart(c, r.x + r.w - 28, r.y + 26, .9f, ACCENT);
        const Programs* pr = svc.guide ? svc.guide(list[i], false) : nullptr; const Program* on = pr ? programAt(*pr, unixNow()) : nullptr;
        auto img = svc.image && !ch.logo.empty() ? svc.image(ch.logo) : nullptr;
        if (img) c.image(*img, { r.x + 50, r.y + 36, 172, 104 }, 8, false);
        c.paragraph(r.x + 14, r.y + (img ? 178 : 142), 244, ch.name, 29, Fonts::SemiBold, WHITE, 34, on && img ? 1 : 2, true);
        if (on) { float w = std::min(244.f, c.measure(on->title, 20, Fonts::Regular)); c.text(r.x + 136 - w / 2, r.y + 232, on->title, 20, Fonts::Regular, SOFT, 244); float q = (float)(unixNow() - on->start) / (float)(on->end - on->start); c.box({ r.x + 26, r.y + 248, 220, 6 }, 3, rgb(0xFFFFFF, .18f)); c.box({ r.x + 26, r.y + 248, 220 * std::clamp(q, 0.f, 1.f), 6 }, 3, ACCENT); }
    }
    Rect bar{ 190, 990, 1692, 74 }; c.box(bar, 28, rgb(0xFFFFFF, .05f)); c.border(bar, 28, 1, rgb(0xFFFFFF, .10f));
    c.clip({ bar.x + 10, bar.y, bar.w - 20, bar.h });
    float total = 0, at = 0; for (int i = 0; i < (int)groups.size(); i++) { float w = c.measure(groupName(i), 27, Fonts::Regular) + 72; if (i < group) at += w; total += w; if (total > at + 3000 && i > group) break; }
    float x = bar.x + 16 - std::max(0.f, at - 500);
    for (int i = 0; i < (int)groups.size() && x < bar.x + bar.w; i++) {
        float w = c.measure(groupName(i), 27, Fonts::Regular) + 72;
        if (x + w > bar.x) { bool on = i == group; hit({ x, bar.y, w, bar.h }, HGroup, i); if (on) c.box({ x + 4, bar.y + 9, w - 8, 56 }, 28, onGroups ? ACCENT : rgb(0xFF9A4D, .32f)); c.text(x + 36, bar.y + 47, groupName(i), 27, on ? Fonts::SemiBold : Fonts::Regular, on && onGroups ? DARK : WHITE); }
        x += w;
    }
    c.unclip();
    if (picking) drawPicker(c);
}
void App::drawPicker(Canvas& c) {
    int total = ((int)groups.size() + PICK_COLS - 1) / PICK_COLS, shown = std::min(total, PICK_ROWS), first = pickFirst = std::clamp(std::clamp(pickFirst, pick / PICK_COLS - PICK_ROWS + 1, pick / PICK_COLS), 0, std::max(0, total - PICK_ROWS)); hits.clear(); hit({ 0, 0, 1920, 1080 }, HBack);
    Rect p{ 190, 84, 1692, 36 + shown * 66.f }; hit(p, HNothing); c.shadow(p, 22, 50, rgb(0, .8f)); c.box(p, 22, rgb(0x1F1A16)); c.border(p, 22, 2, rgb(0xFFFFFF, .14f));
    float w = (p.w - 48) / PICK_COLS;
    for (int i = first * PICK_COLS; i < std::min((int)groups.size(), (first + shown) * PICK_COLS); i++) {
        Rect r{ p.x + 24 + (i % PICK_COLS) * w + 6, p.y + 21 + (i / PICK_COLS - first) * 66.f, w - 12, 60 }; bool f = i == pick; hit(r, HPick, i);
        c.box(r, 12, f ? ACCENT : rgb(0xFFFFFF, .06f)); if (i == group && !f) c.box({ r.x, r.y + 12, 5, 36 }, 2, ACCENT);
        std::string n = std::to_string(inGroup[i].size()); float nw = c.measure(n, 20, Fonts::Regular);
        c.text(r.x + 20, r.y + 39, groupName(i), 24, Fonts::SemiBold, f ? DARK : WHITE, r.w - 60 - nw); c.text(r.x + r.w - 20 - nw, r.y + 38, n, 20, Fonts::Regular, f ? DARK : SOFT);
    }
}
void App::poster(Canvas& c, const Tile& x, Rect r, bool f) {
    if (x.channel >= 0) {
        auto& ch = lib.live[x.channel]; if (f) c.shadow(r, 20, 30, rgb(0xE8772E, .5f)); c.box(r, 20, rgb(0x2A2523), rgb(0x171413)); auto img = svc.image && !ch.logo.empty() ? svc.image(ch.logo) : nullptr;
        if (img) c.image(*img, { r.x + 24, r.y + 60, r.w - 48, 120 }, 8, false); c.paragraph(r.x + 14, r.y + 236, r.w - 28, ch.name, 24, Fonts::SemiBold, WHITE, 30, 3, true); if (f) c.border({ r.x - 5, r.y - 5, r.w + 10, r.h + 10 }, 24, 5, ACCENT); return;
    }
    const std::string& url = x.movie >= 0 ? lib.movies[x.movie].poster : lib.series[x.series].poster;
    if (f) c.shadow(r, 20, 30, rgb(0xE8772E, .5f));
    c.box(r, 20, rgb(0x3A2A22), rgb(0x1A1412));
    if (auto img = svc.image && !url.empty() ? svc.image(url) : nullptr) c.image(*img, r, 20, true);
    else c.paragraph(r.x + 16, r.y + r.h / 2, r.w - 32, tileTitle(x), 26, Fonts::SemiBold, SOFT, 32, 4, true);
    if (heartOn(x)) { c.box({ r.x + 12, r.y + 12, 40, 40 }, 20, rgb(0x1A1210, .85f)); heart(c, r.x + 32, r.y + 32, 1, ACCENT); }
    bool done = x.movie >= 0 && history.seen(lib.movies[x.movie].id);
    if (done) { c.box({ r.x + r.w - 52, r.y + 12, 40, 40 }, 20, rgb(0x1A1210, .85f)); c.line(r.x + r.w - 42, r.y + 33, r.x + r.w - 35, r.y + 40, 4, ACCENT); c.line(r.x + r.w - 35, r.y + 40, r.x + r.w - 22, r.y + 25, 4, ACCENT); }
    if (x.progress > 0) { c.box({ r.x + 14, r.y + r.h - 22, r.w - 28, 8 }, 4, rgb(0, .6f)); c.box({ r.x + 14, r.y + r.h - 22, (r.w - 28) * x.progress, 8 }, 4, ACCENT); }
    if (f) c.border({ r.x - 5, r.y - 5, r.w + 10, r.h + 10 }, 24, 5, ACCENT);
}
void App::drawRows(Canvas& c) {
    drawRail(c); clock(c, 1862);
    if (rows.empty()) { c.text(LEFT, 200, t("empty"), 34, Fonts::Regular, SOFT); return; }
    const Tile& x = rows[row].tiles[rows[row].focus];
    c.text(LEFT, 132, rows[row].title, 22, Fonts::ExtraBold, ACCENT, 1200);
    c.text(LEFT, 214, tileTitle(x), 76, Fonts::ExtraBold, WHITE, 1400);
    int y = x.movie >= 0 ? lib.movies[x.movie].year : lib.series[x.series].year; auto* d = svc.details ? svc.details(x.series >= 0, x.series >= 0 ? x.series : x.movie, false) : nullptr;
    std::string meta = y ? std::to_string(y) : ""; if (d) { if (!d->rating.empty()) meta += (meta.empty() ? "" : "   ·   ") + (d->ratingFrom.empty() ? "" : d->ratingFrom + " ") + d->rating; if (d->minutes) meta += (meta.empty() ? "" : "   ·   ") + std::to_string(d->minutes) + " min"; if (!d->genre.empty()) meta += (meta.empty() ? "" : "   ·   ") + d->genre; }
    c.text(LEFT, 270, meta, 24, Fonts::Regular, rgb(0xD9CFC6), 1100);
    drawRowList(c, rows, row, LEFT, 350, TILES, !onRail);
}
void App::drawDetails(Canvas& c) {
    drawRail(c); clock(c, 1862);
    bool show = cur.series >= 0; float x = show ? LEFT : 640; auto* d = svc.details ? svc.details(show, show ? cur.series : cur.movie, true) : nullptr; bool cast = d && !d->cast.empty();
    if (!show) { Tile p = cur; poster(c, p, { LEFT, 110, 380, 570 }, false); }
    const std::string& title = tileTitle(cur); float width = show && cast ? 880 : 1150;
    int year = show ? lib.series[cur.series].year : lib.movies[cur.movie].year;
    c.paragraph(x, 172, width, title, 60, Fonts::ExtraBold, WHITE, 68, 2);
    float y = 172 + (c.measure(title, 60, Fonts::ExtraBold) > width ? 68 : 0) + 34, mx = x;
    auto pill = [&](const std::string& s, bool gold) { if (s.empty()) return; float w = std::min(420.f, c.measure(s, 22, Fonts::SemiBold)) + 32; if (mx + w > x + width + 60) return; Rect p{ mx, y, w, 40 }; c.box(p, 12, gold ? rgb(0xD9A441) : rgb(0xFFFFFF, .10f)); c.text(mx + 16, y + 28, s, 22, Fonts::SemiBold, gold ? DARK : WHITE, 420); mx += w + 12; };
    if (d && !d->rating.empty()) pill((d->ratingFrom.empty() ? "★" : d->ratingFrom) + " " + d->rating, true);
    pill(year ? std::to_string(year) : "", false); if (d && d->minutes) pill(std::to_string(d->minutes) + " min", false); if (d) pill(d->genre, false); pill(show ? lib.series[cur.series].group : lib.movies[cur.movie].group, false);
    y += 84; if (d && !d->plot.empty()) y += c.paragraph(x, y, width, d->plot, 25, Fonts::Regular, rgb(0xE2D9D0), 37, show ? 4 : 7) + 4;
    if (cast) {
        int n = (int)std::min<size_t>(show ? 5 : 8, d->cast.size()); float pw = show ? 126 : 150, ph = show ? 168 : 206, step = show ? 143 : 206, cx = show ? 1130 : LEFT, cy = show ? 128 : 758;
        if (!show) c.text(cx, 736, t("cast"), 24, Fonts::ExtraBold, rgb(0xFFB27A));
        for (int i = 0; i < n; i++) {
            auto& p = d->cast[i]; Rect b{ cx + (float)i * step, cy, pw, ph }; hit(b, HCast, i); bool f = onCast && i == castAt && !onEpisodes && !onSeasons && !onRail; if (f) c.shadow(b, 18, 24, rgb(0xE8772E, .5f)); c.box(b, 18, rgb(0x3A2A20), rgb(0x15110F)); auto im = svc.image && !p.photo.empty() ? svc.image(p.photo) : nullptr;
            if (im) c.image(*im, b, 18, true); else { std::string a; for (size_t k = 0; k < p.name.size(); k++) if ((!k || p.name[k - 1] == ' ') && std::isupper((unsigned char)p.name[k]) && a.size() < 2) a += p.name[k]; c.text(b.x + pw / 2 - c.measure(a, 40, Fonts::ExtraBold) / 2, b.y + ph / 2 + 14, a, 40, Fonts::ExtraBold, rgb(0xFFB27A, .75f)); }
            if (f) c.border({ b.x - 4, b.y - 4, b.w + 8, b.h + 8 }, 21, 4, ACCENT);
            c.text(b.x, b.y + ph + 28, p.name, show ? 17 : 20, Fonts::SemiBold, WHITE, step - 10); c.text(b.x, b.y + ph + 53, p.role, show ? 15 : 17, Fonts::Regular, SOFT, step - 10);
        }
    }
    if (show) y = std::max(y, 480.f); y = std::min(y, show ? 496.f : 600.f);
    std::string id; std::string what;
    if (show) { auto& e = lib.series[cur.series].episodes; if (episode < (int)e.size()) { id = e[episode].id; char b[32]; std::snprintf(b, sizeof b, ": S%02dE%02d", e[episode].season, e[episode].number); what = b; } } else id = lib.movies[cur.movie].id;
    float bx = x; auto all = buttons();
    for (int i = 0; i < (int)all.size(); i++) {
        auto& b = all[i]; std::string name = b.second + (b.first ? "" : what); bool f = button == i && !onEpisodes && !onCast && !onSeasons && !onRail; float extra = b.first == 0 ? 36 : b.first == 2 ? 40 : 0, w = c.measure(name, 24, Fonts::SemiBold) + 60 + extra; Rect r{ bx, y, w, 64 }; hit(r, HButton, i);
        if (f) c.shadow(r, 32, 26, rgb(0xE8772E, .45f)); c.box(r, 32, f ? ACCENT : rgb(0xFFFFFF, .09f)); float tx = r.x + 30; if (b.first == 0) c.triangle(tx, y + 20, tx, y + 44, tx + 20, y + 32, f ? DARK : WHITE); if (b.first == 2) heart(c, tx + 13, y + 33, 1, f ? DARK : heartOn(cur) ? ACCENT : WHITE);
        c.text(tx + extra, y + 41, name, 24, Fonts::SemiBold, f ? DARK : WHITE); bx += w + 14;
    }
    if (!show) return;
    auto& s = lib.series[cur.series]; if (s.episodes.empty()) { c.text(LEFT, 700, t("empty"), 28, Fonts::Regular, SOFT); return; }
    int first = std::clamp(epFirst, std::max(0, episode - EPISODES + 1), episode); epFirst = first;
    drawSeasons(c);
    auto poster = svc.image && !s.poster.empty() ? svc.image(s.poster) : nullptr;
    for (int i = first; i < std::min((int)s.episodes.size(), first + EPISODES + 1); i++) {
        auto& e = s.episodes[i]; Rect r{ LEFT + (i - first) * 326.f, 650, 300, 169 }; hit(r, HEpisode, i); bool f = onEpisodes && i == episode && !onRail;
        if (f) c.shadow(r, 16, 26, rgb(0xE8772E, .5f)); c.box(r, 16, rgb(0x3A2A22), rgb(0x1A1412)); auto own = svc.image && !e.still.empty() ? svc.image(e.still) : nullptr; if (auto img = own ? own : poster) { c.image(*img, r, 16, true); c.box(r, 16, rgb(0, own ? .2f : .35f)); }
        c.text(r.x + 18, r.y + 46, "E" + std::to_string(e.number), 32, Fonts::ExtraBold, WHITE);
        if (history.seen(e.id)) { c.box({ r.x + 252, r.y + 14, 34, 34 }, 17, ACCENT); c.line(r.x + 261, r.y + 32, r.x + 267, r.y + 38, 4, DARK); c.line(r.x + 267, r.y + 38, r.x + 278, r.y + 25, 4, DARK); }
        else if (double p = history.progress(e.id)) { c.box({ r.x + 14, r.y + 148, 272, 8 }, 4, rgb(0, .6f)); c.box({ r.x + 14, r.y + 148, 272 * (float)p, 8 }, 4, ACCENT); }
        if (f) c.border({ r.x - 5, r.y - 5, 310, 179 }, 20, 5, ACCENT);
        std::string name = episodeName(e.title, s.title); c.text(r.x, r.y + 206, name.empty() ? t("episode") + " " + std::to_string(e.number) : name, 22, Fonts::SemiBold, WHITE, 300);
    }
}
void App::drawOver(Canvas& c, const Card& what) { Card keep = std::move(card); card = what; drawCard(c); card = std::move(keep); }
void App::draw(Canvas& c) {
    c.fromRight(rtl());
    hits.clear();
    if (letter.on) { background(c); drawOver(c, letter); return; }
    if (wall.on) { background(c); drawOver(c, wall); hits.clear(); return; }
    { const Tile* x = scr == Details ? &cur : scr == People && !roles.empty() ? &roles[rolesRow].tiles[roles[rolesRow].focus] : (scr == Movies || scr == Shows) && !rows.empty() ? &rows[row].tiles[rows[row].focus] : nullptr; background(c, x, scr == Details); }
    drawScreen(c); if (demoAsk) drawAskOwn(c);
    if (note.empty()) return;
    float w = std::min(1500.f, c.measure(note, 28, Fonts::SemiBold) + 80); Rect r{ 960 - w / 2, 960, w, 72 };
    c.shadow(r, 36, 30, rgb(0, .7f)); c.box(r, 36, rgb(0x2A211B)); c.border(r, 36, 2, rgb(0xFFFFFF, .16f)); c.text(r.x + 40, r.y + 46, note, 28, Fonts::SemiBold, WHITE, w - 80);
}
static void optionIcon(Canvas& c, int which, float x, float y, Color k) {                     // 36x36
    auto L = [&](float a, float b, float d, float e) { c.line(x + a * 1.5f, y + b * 1.5f, x + d * 1.5f, y + e * 1.5f, 2.8f, k); }; auto B = [&](float a, float b, float w, float h, float r) { c.border({ x + a * 1.5f - 1.4f, y + b * 1.5f - 1.4f, w * 1.5f + 2.8f, h * 1.5f + 2.8f }, r * 1.5f, 2.8f, k); };
    if (which == 0) { B(3, 5, 18, 12, 2); L(8, 21, 16, 21); L(12, 17, 12, 21); } else if (which == 1) { B(3, 3, 18, 18, 9); L(12, 7, 12, 12); L(12, 12, 15, 14); } else if (which == 2) { B(3, 5, 18, 14, 2); L(7, 14, 11, 14); L(13, 14, 17, 14); L(7, 10, 17, 10); }
    else if (which == 3) { B(3, 3, 18, 18, 9); L(8, 12, 11, 15); L(11, 15, 16, 9); } else if (which == 5) { B(5, 11, 14, 10, 2); L(8, 11, 8, 7); L(16, 11, 16, 7); L(8, 7, 10, 4); L(10, 4, 14, 4); L(14, 4, 16, 7); } else if (which == 6) { L(2.5f, 11.5f, 12, 3); L(12, 3, 21.5f, 11.5f); L(5, 10, 5, 20.5f); L(19, 10, 19, 20.5f); L(5, 20.5f, 19, 20.5f); L(10, 20.5f, 10, 14.5f); L(14, 20.5f, 14, 14.5f); L(10, 14.5f, 14, 14.5f); } else { B(3, 3, 18, 18, 9); L(12, 11, 12, 17); L(12, 7.4f, 12, 7.6f); }
}
void App::drawQr(Canvas& c, const std::string& text, float x, float y, float size) {
    auto q = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM); int n = q.getSize(); float k = std::floor(size / (float)(n + 4)), side = k * (float)(n + 4); Rect b{ x + (size - side) / 2, y + (size - side) / 2, side, side }; c.asIs(&b); c.box(b, 16, rgb(0xFFFFFF));
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) if (q.getModule(i, j)) c.box({ b.x + (float)(i + 2) * k, b.y + (float)(j + 2) * k, k, k }, 0, rgb(0));
    c.asIs(nullptr);
}
void App::drawOptions(Canvas& c) {
    c.box({ 519, 0, 1, 1080 }, 0, rgb(0xFFFFFF, .07f)); c.text(74, 116, t("settings"), 52, Fonts::ExtraBold, WHITE, 430);
    for (int i = 0; i < (int)sections.size(); i++) {
        bool on = i == section, f = on && !onLines; Rect r{ 56, 166 + i * 94.f, 436, 84 }; hit(r, HSection, i); Color k = f ? DARK : on ? WHITE : SOFT;
        if (f) c.shadow(r, 22, 26, rgb(0xFF9A4D, .45f)); if (on) c.box(r, 22, f ? ACCENT : rgb(0xFFFFFF, .06f));
        { Rect o{ r.x + 24, r.y + 24, 36, 36 }; c.asIs(&o); optionIcon(c, sections[i].icon, o.x, o.y, k); c.asIs(nullptr); } c.text(r.x + 82, r.y + 53, sections[i].title, 32, Fonts::SemiBold, k, 340);
    }
    if (section >= (int)sections.size()) return;
    auto& s = sections[section]; const float X = 600, W = 1200; c.text(X, 116, s.title, 44, Fonts::ExtraBold, WHITE); clock(c, 1800); float y = 150;
    if (!s.note.empty()) y += c.paragraph(X, y + 20, W, s.note, 26, Fonts::Regular, SOFT, 36, 4) + 8;
    y += 14; const float high = !s.qr.empty() && s.rows.size() > 7 ? 70 : 80;            // many lines: a little closer together
    for (int i = 0; i < (int)s.rows.size(); i++) {
        auto& x = s.rows[i]; bool f = onLines && i == line;
        if (x.kind == Setting::Info) { c.text(X + 30, y + 34, x.label, 24, Fonts::Regular, SOFT, 560); float w = std::min(620.f, c.measure(x.value, 24, Fonts::SemiBold)); c.text(X + W - 30 - w, y + 34, x.value, 24, Fonts::SemiBold, WHITE, 620); y += 48; continue; }
        if (x.kind == Setting::Button) {
            bool qr = !s.qr.empty() && i == 0; Rect r{ X, y, W, qr ? 250.f : x.value.empty() ? 84.f : 122.f }; hit(r, HLine, i); if (f) c.shadow(r, 24, 26, rgb(0xFF9A4D, .45f)); c.box(r, 24, f ? ACCENT : rgb(0xFFFFFF, .07f)); c.border(r, 24, 2, f ? rgb(0xFFC08F) : rgb(0xFFFFFF, .10f));
            float w = qr ? W - 330 : W - 64; c.text(r.x + 32, r.y + (qr ? 62 : x.value.empty() ? 53 : 54), x.label, 32, Fonts::ExtraBold, f ? DARK : WHITE, w); if (!x.value.empty()) c.paragraph(r.x + 32, r.y + (qr ? 104 : 92), w, x.value, 24, Fonts::Regular, f ? rgb(0x3A2010) : SOFT, 34, qr ? 3 : 1);
            if (qr) { drawQr(c, s.qr, r.x + W - 236, r.y + 20, 210); c.text(r.x + 32, r.y + 216, s.qrText, 28, Fonts::ExtraBold, f ? DARK : ACCENT, w); }
            y += r.h + 20; continue;
        }
        const float top = y; y -= (80 - high) / 2; Rect r{ X, top, W, high }; hit(r, HLine, i); if (f) { c.box(r, 20, rgb(0xFF9A4D, .14f)); c.border(r, 20, 2, ACCENT); } else if (i && s.rows[i - 1].kind != Setting::Button) c.box({ X, top - 3, W, 1 }, 0, rgb(0xFFFFFF, .06f));
        c.text(r.x + 30, y + 51, x.label, 29, Fonts::SemiBold, WHITE, 560); float right = r.x + W - 30, vw = std::min(560.f, c.measure(x.value, 28, Fonts::Regular)); Color v = f ? WHITE : SOFT; bool cycle = x.kind == Setting::Cycle;
        if (cycle) { hit({ right - 40, y, 70, 80 }, HMore, i); c.line(right - 14, y + 31, right - 5, y + 40, 4, ACCENT); c.line(right - 5, y + 40, right - 14, y + 49, 4, ACCENT); right -= 40; c.text(right - vw, y + 50, x.value, 28, Fonts::Regular, v, 560); float l = right - vw - 26; hit({ l - 24, y, 48, 80 }, HLess, i); c.line(l + 4, y + 31, l - 5, y + 40, 4, ACCENT); c.line(l - 5, y + 40, l + 4, y + 49, 4, ACCENT); }
        else { c.line(right - 12, y + 32, right - 4, y + 40, 3, rgb(0x7D736B)); c.line(right - 4, y + 40, right - 12, y + 48, 3, rgb(0x7D736B)); c.text(right - 34 - vw, y + 50, x.value, 28, Fonts::Regular, v, 560); }
        y = top + high + 8;
    }
    if (!s.status.empty()) c.text(X, y + 40, s.status, 26, Fonts::SemiBold, rgb(0x8FD19E), W);
    if (!choices.empty()) drawChoices(c);
    if (card.on) drawCard(c);
}
void App::drawChoices(Canvas& c) {
    constexpr int SHOWN = 11; int n = (int)choices.size(), shown = std::min(n, SHOWN), first = choiceFirst = std::clamp(std::clamp(choiceFirst, choiceAt - SHOWN + 1, choiceAt), 0, std::max(0, n - SHOWN));
    hits.clear(); hit({ 0, 0, 1920, 1080 }, HBack); c.box({ 0, 0, 1920, 1080 }, 0, rgb(0, .6f)); float h = 130 + shown * 70.f; Rect p{ 560, 540 - h / 2, 800, h }; hit(p, HNothing); c.box(p, 30, rgb(0x1F1A16)); c.border(p, 30, 2, rgb(0xFFFFFF, .16f)); c.text(p.x + 44, p.y + 68, choiceTitle, 34, Fonts::ExtraBold, WHITE, 710);
    for (int i = first; i < first + shown; i++) {
        Rect r{ p.x + 24, p.y + 104 + (i - first) * 70.f, p.w - 48, 64 }; hit(r, HChoice, i); bool f = i == choiceAt; if (f) c.box(r, 18, ACCENT); Color k = f ? DARK : WHITE; float x = r.x + 26;
        if (!ticked.empty()) { Rect b{ x, r.y + 16, 32, 32 }; if (ticked[i]) c.box(b, 9, f ? DARK : ACCENT); c.border(b, 9, 3, f ? DARK : ticked[i] ? ACCENT : SOFT); if (ticked[i]) { Color m = f ? ACCENT : DARK; c.line(b.x + 8, b.y + 17, b.x + 14, b.y + 23, 4, m); c.line(b.x + 14, b.y + 23, b.x + 25, b.y + 10, 4, m); } x += 54; }
        c.text(x, r.y + 43, choices[i], 29, f ? Fonts::SemiBold : Fonts::Regular, k, r.x + r.w - x - 20);
    }
    if (n > SHOWN) { float th = (float)shown * 70.f, k = th * SHOWN / (float)n; c.box({ p.x + p.w - 14, p.y + 104 + (th - k) * (float)first / (float)(n - SHOWN), 5, k }, 2, rgb(0xFFFFFF, .3f)); }
}
void App::drawCard(Canvas& c) {
    hits.clear(); hit({ 0, 0, 1920, 1080 }, HBack);
    c.box({ 0, 0, 1920, 1080 }, 0, rgb(0, .65f)); Rect p{ 330, 210, 1260, 660 }; c.shadow(p, 40, 50, rgb(0, .8f)); c.box(p, 40, rgb(0x1F1A16)); c.border(p, 40, 2, rgb(0xFFFFFF, .16f));
    float w = card.qr.empty() ? 1120 : 700; int big = 50; while (big > 34 && c.measure(card.title, big, Fonts::ExtraBold) > w) big -= 2; c.text(p.x + 70, p.y + 110, card.title, big, Fonts::ExtraBold, WHITE, w);
    float y = p.y + 180 + c.paragraph(p.x + 70, p.y + 180, w, card.text, 28, Fonts::Regular, SOFT, 40, card.code.empty() ? 10 : 7);
    if (!card.code.empty()) { int size = 84; while (size > 30 && c.measure(card.code, size, Fonts::ExtraBold) > w) size -= 4; c.text(p.x + 70, y + 70, card.code, size, Fonts::ExtraBold, ACCENT, w); }
    if (!card.status.empty()) c.text(p.x + 70, p.y + 600, card.status, 28, Fonts::SemiBold, WHITE, w);
    if (!card.qr.empty()) drawQr(c, card.qr, p.x + p.w - 390, p.y + 150, 330);
}
void App::drawScreen(Canvas& c) { switch (scr) { case Menu: drawMenu(c); break; case Live: drawLive(c); break; case Movies: case Shows: drawRows(c); break; case Details: drawDetails(c); break; case Options: drawOptions(c); break; case Search: drawSearch(c); break; case Guide: drawGuide(c); break; case People: drawPeople(c); }
    if (reviewsOpen) drawReviews(c);
    if (pinOpen) drawPin(c); }
}
