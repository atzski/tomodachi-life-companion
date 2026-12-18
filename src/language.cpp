// SPDX-License-Identifier: GPL-3.0-or-later
#include "language.h"

#include <algorithm>

namespace tlc {
namespace {

constexpr std::array<const char*, LangCount> Codes{"JPja", "USen", "USes", "USfr", "EUen", "EUes", "EUfr",
                                                   "EUde", "EUit", "EUnl", "KRko", "CNzh", "TWzh"};

// French only: the other languages write a month as a number, as the game does.
constexpr std::array<const char*, 12> Months{"janvier", "février", "mars", "avril", "mai", "juin",
                                            "juillet", "août", "septembre", "octobre", "novembre", "décembre"};

struct Entry {
    Word word;
    const char* text;
};
// In the order of Word. Ours, all of them: no word of the game is kept here.
constexpr std::array<Entry, WordCount> French{{
    {Word::TabIsland, "Île"},
    {Word::TabResidents, "Habitants"},
    {Word::TabRelations, "Relations"},
    {Word::TabItems, "Objets"},
    {Word::ShelfFood, "Nourriture"},
    {Word::ShelfClothes, "Vêtements"},
    {Word::ShelfOutfits, "Tenues"},
    {Word::ShelfTreasures, "Trésors"},
    {Word::ShelfOutdoor, "Objets d'extérieur"},
    {Word::ShelfFloors, "Sols"},
    {Word::ShelfStyles, "Styles"},
    {Word::ShelfCreations, "Créations"},
    {Word::NothingInStock, "Rien en stock dans cette catégorie."},
    {Word::ShelfUnreadable, "Cette catégorie ne peut pas être lue dans la sauvegarde."},
    {Word::NoCreation, "Aucune création pour l'instant."},
    {Word::CreationsUnreadable, "Les créations ne peuvent pas être lues."},
    {Word::MapButton, "Carte"},
    {Word::Unavailable, "Indisponible"},
    {Word::NameUnavailable, "Nom indisponible"},
    {Word::TieOther, "?"},
    {Word::TieKnow, "Connaissance"},
    {Word::TieFriend, "Ami"},
    {Word::TieExFriend, "Ex-ami"},
    {Word::TieLover, "En couple"},
    {Word::TieExLover, "Ex"},
    {Word::TieCouple, "Mariage"},
    {Word::TieDivorce, "Divorce"},
    {Word::TieParent, "Parent"},
    {Word::TieChild, "Enfant"},
    {Word::TieOlder, "Aîné"},
    {Word::TieYounger, "Cadet"},
    {Word::TieGrandParent, "Grand-parent"},
    {Word::TieGrandChild, "Petit-enfant"},
    {Word::TieRelative, "Famille"},
    {Word::Fight, "Dispute"},
    {Word::NoTieYet, "Aucune relation pour le moment"},
    {Word::TiesUnavailable, "Relations indisponibles"},
    {Word::Level, "Niv. \x01"},
    {Word::Happiness, "Bonheur"},
    {Word::MostLiked, "Méga préféré / Super préféré"},
    {Word::Liked, "Préférés"},
    {Word::Disliked, "Détesté / Super détesté"},
    {Word::FoodNotGiven, "Pas encore donné"},
    {Word::OtherRankings, "Autres classements"},
    {Word::NoFood, "Aucun"},
    {Word::Relations, "Relations"},
    {Word::NoneYet, "Aucune pour le moment"},
    {Word::NoneReadable, "Indisponibles"},
    {Word::SeeListFirst, "Ouvre la liste des"},
    {Word::SeeListSecond, "habitants du jeu"},
    {Word::Birthday, "Anniversaire"},
    {Word::Age, "Âge"},
    {Word::Mood, "Humeur"},
    {Word::House, "Logement"},
    {Word::MoodNone, "Aucune"},
    {Word::MoodNormal, "Normale"},
    {Word::MoodGood, "Bonne"},
    {Word::MoodIrritate, "Agacement"},
    {Word::MoodDeject, "Abattement"},
    {Word::MoodCareless, "Insouciance"},
    {Word::MoodAngry, "Colère"},
    {Word::MoodDepress, "Déprime"},
    {Word::MoodWorry, "Inquiétude"},
    {Word::SheetButton, "Fiche"},
    {Word::JournalArrived, "Nouvel habitant"},
    {Word::JournalLeft, "A quitté l'île"},
    {Word::JournalMoved, "Déménagement"},
    {Word::JournalTogether, "Vivent ensemble"},
    {Word::JournalBuilding, "Nouveau bâtiment"},
}};
static_assert([] {
    for (std::size_t i = 0; i < French.size(); ++i)
        if (std::size_t(French[i].word) != i || !French[i].text)
            return false;
    return true;
}(), "a word without its French, or out of order");

// The other languages. Where the game says the same thing somewhere its term is the one used (tests/test_lang.inc
// compares them with the player's game); the rest is our own translation, not yet read by native speakers.
struct Row {
    Word word;
    std::array<const char*, 9> text; // English, Spanish, German, Italian, Dutch, Japanese, Korean, Chinese of CNzh, of TWzh
};
constexpr std::array<Row, WordCount> Others{{
    {Word::TabIsland, {"Island", "Isla", "Insel", "Isola", "Eiland", "島", "섬", "岛屿", "島嶼"}},
    {Word::TabResidents, {"Residents", "Residentes", "Bewohner", "Abitanti", "Bewoners", "住人", "주민", "居民", "居民"}},
    {Word::TabRelations, {"Relations", "Relaciones", "Beziehungen", "Relazioni", "Relaties", "人間関係", "인간관계", "人际关系", "人際關係"}},
    {Word::TabItems, {"Items", "Objetos", "Objekte", "Oggetti", "Voorwerpen", "アイテム", "아이템", "物品", "物品"}},
    {Word::ShelfFood, {"Food", "Comida", "Essen", "Cibo", "Eten", "食べ物", "음식", "食物", "食物"}},
    {Word::ShelfClothes, {"Clothing", "Ropa", "Kleidung", "Vestiario", "Kleding", "服", "옷", "服装", "服裝"}},
    {Word::ShelfOutfits, {"Outfits", "Atuendos", "Outfits", "Completi", "Outfits", "コーデ", "코디", "穿搭", "穿搭"}},
    {Word::ShelfTreasures, {"Treasures", "Tesoros", "Schätze", "Tesori", "Schatten", "お宝", "보물", "宝物", "寶物"}},
    {Word::ShelfOutdoor, {"Objects", "Mobiliario urbano", "Ausbauelemente", "Urbanistica", "Eilandvoorwerpen", "オブジェ", "구조물", "物件", "物件"}},
    {Word::ShelfFloors, {"Landscaping", "Terrenos", "Landschaftselemente", "Paesaggio", "Terrein en wegen", "地面", "지면", "地面", "地面"}},
    {Word::ShelfStyles, {"Interior Sets", "Sets de interior", "Inneneinrichtung", "Set da interno", "Interieursets", "インテリアセット", "인테리어 세트", "家居布置组合", "家居布置組合"}},
    {Word::ShelfCreations, {"Creations", "Creaciones", "Kreationen", "Creazioni", "Creaties", "作ったもの", "만든 물건", "制作的物品", "製作的物品"}},
    {Word::NothingInStock, {"Nothing in this category.", "No hay nada en esta categoría.", "In dieser Kategorie ist nichts vorhanden.", "Non c'è nulla in questa categoria.", "Niets in deze categorie.", "このカテゴリーには何もありません。", "이 카테고리에는 아무것도 없습니다.", "此类别中没有物品。", "此類別中沒有物品。"}},
    {Word::ShelfUnreadable, {"This category can't be read from the save data.", "Esta categoría no se puede leer en los datos guardados.", "Diese Kategorie kann nicht aus den Speicherdaten gelesen werden.", "Impossibile leggere questa categoria dai dati di salvataggio.", "Deze categorie kan niet uit de opslagdata worden gelezen.", "セーブデータからこのカテゴリーを読み込めません。", "저장 데이터에서 이 카테고리를 읽을 수 없습니다.", "无法从存档数据中读取此类别。", "無法從存檔資料中讀取此類別。"}},
    {Word::NoCreation, {"No creations yet.", "Aún no hay creaciones.", "Noch keine Kreationen.", "Ancora nessuna creazione.", "Nog geen creaties.", "まだ作ったものはありません。", "아직 만든 물건이 없습니다.", "还没有制作的物品。", "還沒有製作的物品。"}},
    {Word::CreationsUnreadable, {"The creations can't be read.", "No se pueden leer las creaciones.", "Die Kreationen können nicht gelesen werden.", "Impossibile leggere le creazioni.", "De creaties kunnen niet worden gelezen.", "作ったものを読み込めません。", "만든 물건을 읽을 수 없습니다.", "无法读取制作的物品。", "無法讀取製作的物品。"}},
    {Word::MapButton, {"Map", "Mapa", "Karte", "Mappa", "Kaart", "マップ", "지도", "地图", "地圖"}},
    {Word::Unavailable, {"Unavailable", "No disponible", "Nicht verfügbar", "Non disponibile", "Niet beschikbaar", "不明", "알 수 없음", "无法读取", "無法讀取"}},
    {Word::NameUnavailable, {"Name unavailable", "Nombre no disponible", "Name nicht verfügbar", "Nome non disponibile", "Naam niet beschikbaar", "名前不明", "이름을 알 수 없음", "无法读取名称", "無法讀取名稱"}},
    {Word::TieOther, {"?", "?", "?", "?", "?", "？", "?", "？", "？"}},
    {Word::TieKnow, {"Acquaintance", "Conocido", "Bekannter", "Conoscente", "Bekende", "顔見知り", "면식 있음", "认识的人", "互相認識"}},
    {Word::TieFriend, {"Friend", "Amigo", "Freund", "Amico", "Vriend", "友達", "친구", "朋友", "朋友"}},
    {Word::TieExFriend, {"Ex-friend", "Examigo", "Einstiger Freund", "Ex amico", "Vroegere vriend", "元友達", "옛 친구", "前朋友", "前朋友"}},
    {Word::TieLover, {"Sweetheart", "Novio", "Partner", "Ragazzo", "Liefje", "恋人", "연인", "恋人", "戀人"}},
    {Word::TieExLover, {"Ex-sweetheart", "Exnovio", "Ex-Partner", "Ex ragazzo", "Ex-liefje", "元恋人", "옛 연인", "前恋人", "前戀人"}},
    {Word::TieCouple, {"Spouse", "Marido", "Ehepartner", "Marito", "Man", "結婚相手", "배우자", "配偶", "配偶"}},
    {Word::TieDivorce, {"Ex-spouse", "Exmarido", "Ex-Ehepartner", "Ex marito", "Ex-man", "元結婚相手", "옛 배우자", "前配偶", "前配偶"}},
    {Word::TieParent, {"Parent", "Padre", "Vater", "Padre", "Vader", "親", "부모", "父母", "父母"}},
    {Word::TieChild, {"Child", "Hijo", "Sohn", "Figlio", "Zoon", "子", "자식", "子女", "子女"}},
    {Word::TieOlder, {"Big sibling", "Hermano mayor", "Großer Bruder", "Fratello maggiore", "Oudere broer", "兄 / 姉", "손위 형제", "哥哥 / 姐姐", "哥哥／姊姊"}},
    {Word::TieYounger, {"Little sibling", "Hermano menor", "Kleiner Bruder", "Fratello minore", "Jongere broer", "弟 / 妹", "손아래 형제", "弟弟 / 妹妹", "弟弟／妹妹"}},
    {Word::TieGrandParent, {"Grandparent", "Abuelo", "Opa", "Nonno", "Opa", "祖父母", "조부모", "祖父母", "祖父母"}},
    {Word::TieGrandChild, {"Grandchild", "Nieto", "Enkel", "Nipote", "Kleinzoon", "孫", "손주", "孙子女", "孫子女"}},
    {Word::TieRelative, {"Relative", "Pariente", "Verwandter", "Parente", "Familielid", "親せき", "친척", "亲戚", "親戚"}},
    {Word::Fight, {"Arguing", "Riña", "Zerstritten", "Litigio", "Hebben ruzie", "ケンカ", "다툼", "吵架", "吵架"}},
    {Word::NoTieYet, {"No relationships yet", "Aún no hay relaciones", "Noch keine Beziehungen", "Ancora nessuna relazione", "Nog geen relaties", "まだ知り合いがいません", "아직 맺은 관계가 없습니다", "暂无人际关系", "目前沒有人際關係"}},
    {Word::TiesUnavailable, {"Relationships unavailable", "Relaciones no disponibles", "Beziehungen nicht verfügbar", "Relazioni non disponibili", "Relaties niet beschikbaar", "人間関係を読み込めません", "인간관계를 읽을 수 없습니다", "无法读取人际关系", "無法讀取人際關係"}},
    {Word::Level, {"Lv. \x01", "Niv. \x01", "Lv. \x01", "Lv. \x01", "Niv. \x01", "Lv.\x01", "Lv.\x01", "Lv.\x01", "Lv.\x01"}},
    {Word::Happiness, {"Happiness", "Felicidad", "Zufriedenheit", "Felicità", "Geluk", "満足度", "만족도", "满足度", "滿足度"}},
    {Word::MostLiked, {"All-Time Favourites", "Megafavorito y superfavorito", "Mag supergern/Mag sehr gern", "Super preferiti/Preferiti", "Verrukkelijk", "超大好物 / 大好物", "가장 좋아하는 음식 / 좋아하는 음식", "特别喜欢 / 很喜欢", "超級喜歡 / 最喜歡"}},
    {Word::Liked, {"Enjoys", "Favoritos", "Mag gern", "Graditi", "Lekker", "好物", "그럭저럭 좋아하는 음식", "喜欢", "喜歡"}},
    {Word::Disliked, {"Absolutely Hates", "Megaodiado y superodiado", "Mag gar nicht/verabscheut", "Detestati/Super detestati", "Verschrikkelijk", "苦手 / 超苦手", "싫어하는 음식 / 가장 싫어하는 음식", "讨厌 / 特别讨厌", "討厭 / 超級討厭"}},
    {Word::FoodNotGiven, {"Not given yet", "Aún sin dar", "Noch nicht gegeben", "Non ancora dato", "Nog niet gegeven", "まだあげていません", "아직 주지 않음", "还没给过", "還沒給過"}},
    {Word::OtherRankings, {"See other rankings", "Ver otra lista", "Andere Rangliste", "Vedi altra classifica", "Andere ranglijst", "ランキング切替", "랭킹 전환", "切换排名", "切換排名"}},
    {Word::NoFood, {"None", "Ninguno", "Keine", "Nessuno", "Geen", "なし", "없음", "无", "無"}},
    {Word::Relations, {"Relationships", "Relaciones", "Beziehungen", "Relazioni", "Relaties", "人間関係", "인간관계", "人际关系", "人際關係"}},
    {Word::NoneYet, {"None yet", "Aún no hay", "Noch keine", "Ancora nessuna", "Nog geen", "まだありません", "아직 없습니다", "暂无", "目前沒有"}},
    {Word::NoneReadable, {"Unavailable", "No disponibles", "Nicht verfügbar", "Non disponibili", "Niet beschikbaar", "不明", "알 수 없음", "无法读取", "無法讀取"}},
    {Word::SeeListFirst, {"Open the game's", "Abre la lista de", "Öffne im Spiel die", "Apri l'elenco degli", "Open in het spel", "ゲームの住人リストを", "게임에서 주민 목록을", "请在游戏中", "請在遊戲中"}},
    {Word::SeeListSecond, {"resident list", "residentes del juego", "Bewohnerliste", "abitanti nel gioco", "de bewonerslijst", "開いてください", "열어 주세요", "打开居民列表", "開啟居民列表"}},
    {Word::Birthday, {"Birthday", "Cumpleaños", "Geburtstag", "Compleanno", "Verjaardag", "誕生日", "생일", "生日", "生日"}},
    {Word::Age, {"Age", "Edad", "Alter", "Età", "Leeftijd", "年齢", "나이", "年龄", "年齡"}},
    {Word::Mood, {"Mood", "Humor", "Stimmung", "Umore", "Humeur", "きげん", "기분", "心情", "心情"}},
    {Word::House, {"Home", "Vivienda", "Zuhause", "Casa", "Huis", "家", "집", "住家", "住家"}},
    {Word::MoodNone, {"None", "Ninguno", "Keine", "Nessuno", "Geen", "なし", "없음", "无", "無"}},
    {Word::MoodNormal, {"Normal", "Normal", "Normal", "Normale", "Normaal", "ふつう", "보통", "普通", "普通"}},
    {Word::MoodGood, {"Good", "Bueno", "Gut", "Buono", "Goed", "よい", "좋음", "良好", "良好"}},
    {Word::MoodIrritate, {"Irritated", "Irritado", "Genervt", "Irritato", "Geïrriteerd", "イライラ", "짜증", "烦躁", "煩躁"}},
    {Word::MoodDeject, {"Dejected", "Desanimado", "Geknickt", "Abbattuto", "Neerslachtig", "しょんぼり", "시무룩", "沮丧", "沮喪"}},
    {Word::MoodCareless, {"Carefree", "Relajado", "Sorglos", "Spensierato", "Zorgeloos", "のんき", "태평", "悠哉", "悠哉"}},
    {Word::MoodAngry, {"Angry", "Enfadado", "Wütend", "Arrabbiato", "Boos", "怒り", "화남", "生气", "生氣"}},
    {Word::MoodDepress, {"Down", "Triste", "Traurig", "Depresso", "Somber", "落ち込み", "우울", "失落", "失落"}},
    {Word::MoodWorry, {"Worried", "Preocupado", "Besorgt", "Preoccupato", "Bezorgd", "心配", "걱정", "担心", "擔心"}},
    {Word::SheetButton, {"Profile", "Perfil", "Profil", "Profilo", "Profiel", "プロフィール", "프로필", "个人资料", "個人資料"}},
    {Word::JournalArrived, {"New resident", "Nuevo residente", "Neuer Bewohner", "Nuovo abitante", "Nieuwe bewoner", "新しい住人", "새 주민", "新居民", "新居民"}},
    {Word::JournalLeft, {"Left the island", "Dejó la isla", "Hat die Insel verlassen", "Ha lasciato l'isola", "Heeft het eiland verlaten", "島を離れました", "섬을 떠났습니다", "离开了岛屿", "離開了島嶼"}},
    {Word::JournalMoved, {"Moved house", "Mudanza", "Umgezogen", "Trasloco", "Verhuisd", "引っ越し", "이사", "搬家", "搬家"}},
    {Word::JournalTogether, {"Living together", "Viven en la misma casa", "Wohnen zusammen", "Vivono insieme", "Wonen samen", "いっしょに暮らしています", "함께 삽니다", "住在一起", "住在一起"}},
    {Word::JournalBuilding, {"New building", "Nuevo edificio", "Neues Gebäude", "Nuovo edificio", "Nieuw gebouw", "新しい建物", "새 건물", "新建筑", "新建築"}},
    // A word added above needs its line here too, in the same order.
}};
static_assert([] {
    for (std::size_t i = 0; i < Others.size(); ++i)
        if (std::size_t(Others[i].word) != i || std::ranges::count(Others[i].text, nullptr) != 0)
            return false;
    return true;
}(), "a word without its translations, or out of order");

// Where the game does not say the same on both sides of the ocean: the table above is the one of Europe.
struct Regional {
    Lang lang;
    Word word;
    const char* text;
};
constexpr Regional Americas[]{
    {Lang::USen, Word::ShelfStyles, "Interior sets"},
    {Lang::USen, Word::Fight, "Fighting"},
    {Lang::USen, Word::MostLiked, "Loves"},
    {Lang::USen, Word::Liked, "Likes"},
    {Lang::USen, Word::Disliked, "Loathes"},
    {Lang::USen, Word::OtherRankings, "More info"},
    {Lang::USen, Word::TieOlder, "Older sibling"},
    {Lang::USen, Word::TieYounger, "Younger sibling"},
    {Lang::USen, Word::TieChild, "Kid"},
    {Lang::USen, Word::TieGrandChild, "Grandkid"},
    {Lang::USes, Word::TabResidents, "Habitantes"},
    {Lang::USes, Word::ShelfOutfits, "Conjuntos"},
    {Lang::USes, Word::ShelfStyles, "Sets de interiores"},
    {Lang::USes, Word::SeeListSecond, "habitantes del juego"},
    {Lang::USes, Word::Fight, "De pleito"},
    {Lang::USes, Word::TieCouple, "Esposo"},
    {Lang::USes, Word::TieDivorce, "Exesposo"},
    {Lang::USes, Word::TieParent, "Papá"},
};

} // namespace

const char* CodeOf(Lang lang) {
    return Codes[std::min(std::size_t(lang), LangCount - 1)];
}

std::optional<Lang> LangOf(std::string_view code) {
    const auto at = std::ranges::find(Codes, code);
    return at == Codes.end() ? std::nullopt : std::optional{Lang(at - Codes.begin())};
}

Lang LanguageOf(std::string_view code, bool begun) {
    const auto lang = LangOf(code).value_or(DefaultLang);
    return lang == Lang::JPja && !begun ? DefaultLang : lang;
}

Script ScriptOf(Lang lang) {
    switch (lang) {
    case Lang::JPja: return Script::Japanese;
    case Lang::KRko: return Script::Korean;
    case Lang::CNzh: return Script::Simplified;
    case Lang::TWzh: return Script::Traditional;
    default: return Script::Latin;
    }
}

const char* Say(Lang lang, Word word) {
    if (word >= Word::Count)
        return "";
    const auto at = std::size_t(word);
    for (const auto& other : Americas)
        if (other.lang == lang && other.word == word)
            return other.text;
    switch (lang) {
    case Lang::EUfr: case Lang::USfr: return French[at].text;
    case Lang::EUes: case Lang::USes: return Others[at].text[1];
    case Lang::EUde: return Others[at].text[2];
    case Lang::EUit: return Others[at].text[3];
    case Lang::EUnl: return Others[at].text[4];
    case Lang::JPja: return Others[at].text[5];
    case Lang::KRko: return Others[at].text[6];
    case Lang::CNzh: return Others[at].text[7];
    case Lang::TWzh: return Others[at].text[8];
    default: return Others[at].text[0];
    }
}

std::string BirthDate(Lang lang, int day, int month) {
    if (day < 1 || day > 31 || month < 1 || month > 12)
        return "";
    const auto d = std::to_string(day), m = std::to_string(month);
    const auto two = [](const std::string& n) { return n.size() < 2 ? "0" + n : n; };
    switch (lang) {
    case Lang::EUfr: case Lang::USfr: return d + " " + Months[std::size_t(month - 1)];
    case Lang::USen: return m + "/" + d;
    case Lang::USes: return d + "/" + m;
    case Lang::EUes: return d + "-" + m;
    case Lang::EUde: return two(d) + "." + two(m) + ".";
    case Lang::EUnl: return two(d) + "-" + two(m);
    case Lang::JPja: case Lang::CNzh: case Lang::TWzh: return m + "月" + d + "日";
    case Lang::KRko: return m + "월 " + d + "일";
    default: return two(d) + "/" + two(m);
    }
}

std::string DayRange(Lang lang, int day, int month, int to_day, int to_month) {
    const auto from = BirthDate(lang, day, month), to = BirthDate(lang, to_day, to_month);
    if (from.empty() || to.empty() || from == to)
        return to;
    const bool once = month == to_month && (lang == Lang::EUfr || lang == Lang::USfr); // the month in letters is said once
    return (once ? std::to_string(day) : from) + " – " + to;
}

std::string Age(Lang lang, int years) {
    const auto n = std::to_string(years);
    switch (lang) {
    case Lang::EUfr: case Lang::USfr: return n + (years > 1 ? " ans" : " an");
    case Lang::EUes: case Lang::USes: return n + (years == 1 ? " año" : " años");
    case Lang::JPja: return n + "歳";
    case Lang::KRko: return n + "살";
    case Lang::CNzh: return n + "岁";
    case Lang::TWzh: return n + "歲";
    default: return n;
    }
}

std::string Fill(std::string_view text, std::string_view first, std::string_view second) {
    std::string out;
    for (const char c : text) {
        if (c == '\x01')
            out += first;
        else if (c == '\x02')
            out += second;
        else
            out += c;
    }
    return out;
}

} // namespace tlc
