/* The game's texts that speak of the console say what is true on a PC: closing the game while it saves, playing in one place,
 * a controller for each player in ScreamPark. Changed in the language's text table as it is read. */
#ifndef PC_TEXTS_H
#define PC_TEXTS_H
#include <stdint.h>
#include <string.h>

enum { TEXT_CONTROLLERS = 0x5A7B4623, TEXT_SAVING = 0x7F7D812A, TEXT_ONE_PLACE = 0x876C213A };
/* the languages in the order of the table's own number */
enum { L_EN_US, L_JA, L_KO, L_ZH_CN, L_ZH_TW, L_FR_CA, L_ES_US, L_FR_FR, L_ES_ES, L_EN_GB, L_DE, L_IT, L_NL };
/* `now` takes the place of `was` in the text and is never longer */
static const struct { uint32_t id, language; const uint16_t *was, *now; } PC_TEXTS[] = {
    {TEXT_SAVING, L_EN_US, u"turn off your console", u"close the game"},
    {TEXT_SAVING, L_EN_GB, u"turn off your console", u"close the game"},
    {TEXT_SAVING, L_JA, u"[rb]本体[/rb][rt]ほんたい[/rt]の[rb]電源[/rb][rt]でんげん[/rt]を OFFにしないでください", u"ゲームを [rb]終了[/rb][rt]しゅうりょう[/rt]しないでください"},
    {TEXT_SAVING, L_KO, u"본체의 전원을 끄지", u"게임을 종료하지"},
    {TEXT_SAVING, L_ZH_CN, u"关闭主机电源", u"关闭游戏"},
    {TEXT_SAVING, L_ZH_TW, u"關閉主機電源", u"關閉遊戲"},
    {TEXT_SAVING, L_FR_CA, u"N'éteignez pas la console", u"Ne quittez pas le jeu"},
    {TEXT_SAVING, L_FR_FR, u"N'éteignez pas la console", u"Ne quittez pas le jeu"},
    {TEXT_SAVING, L_ES_US, u"No apagues la consola", u"No cierres el juego"},
    {TEXT_SAVING, L_ES_ES, u"No apagues la consola", u"No cierres el juego"},
    {TEXT_SAVING, L_DE, u"Schalte die Konsole nicht aus", u"Beende das Spiel nicht"},
    {TEXT_SAVING, L_IT, u"Non spegnere la console", u"Non chiudere il gioco"},
    {TEXT_SAVING, L_NL, u"Zet daarom je systeem niet uit", u"Sluit de game daarom niet af"},

    {TEXT_ONE_PLACE, L_EN_US, u"on a single console", u"in one place"},
    {TEXT_ONE_PLACE, L_EN_GB, u"on a single console", u"in one place"},
    {TEXT_ONE_PLACE, L_JA, u"Nintendo Switch １[rb]台[/rb][rt]だい[/rt]で ", u""},
    {TEXT_ONE_PLACE, L_KO, u"Nintendo Switch 1대로", u"한자리에서"},
    {TEXT_ONE_PLACE, L_ZH_CN, u"只要有1台Nintendo Switch，就", u""},
    {TEXT_ONE_PLACE, L_ZH_TW, u"只要有一台Nintendo Switch，就", u""},
    {TEXT_ONE_PLACE, L_FR_CA, u"sur une même console", u"au même endroit"},
    {TEXT_ONE_PLACE, L_FR_FR, u"sur une seule console", u"au même endroit"},
    {TEXT_ONE_PLACE, L_ES_US, u"con una sola consola", u"en un mismo lugar"},
    {TEXT_ONE_PLACE, L_ES_ES, u"con una única consola", u"en un mismo sitio"},
    {TEXT_ONE_PLACE, L_DE, u"auf dieser Konsole", u"zusammen"},
    {TEXT_ONE_PLACE, L_IT, u"con una sola console", u"insieme"},
    {TEXT_ONE_PLACE, L_NL, u"op één systeem", u"op één plek"},

    {TEXT_CONTROLLERS, L_EN_US, u" can only[p]be played with horizontal Joy-Con controllers[p]or Nintendo Switch Pro Controllers.", u"[p]needs a controller for each player."},
    {TEXT_CONTROLLERS, L_EN_GB, u" can only[p]be played with horizontal Joy-Con controllers[p]or Nintendo Switch Pro Controllers.", u"[p]needs a controller for each player."},
    {TEXT_CONTROLLERS, L_JA, u"Joy-Con[rb]横持[/rb][rt]よこも[/rt]ち か Proコントローラー のみ[p][rb]使用[/rb][rt]しよう[/rt]することが できます", u"コントローラーが [rb]人数分[/rb][rt]にんずうぶん[/rt] [rb]必要[/rb][rt]ひつよう[/rt]です"},
    {TEXT_CONTROLLERS, L_KO, u"Joy-Con 가로 잡기 혹은 Pro 컨트롤러만[p]사용할 수 있습니다", u"인원수만큼 컨트롤러가 필요합니다"},
    {TEXT_CONTROLLERS, L_ZH_CN, u"可以横握Joy-Con，[p]或只使用Pro手柄来游玩。", u"每人需要一个手柄。"},
    {TEXT_CONTROLLERS, L_ZH_TW, u"可以橫握Joy-Con[p]或只使用Pro控制器。", u"每人需要一個控制器。"},
    {TEXT_CONTROLLERS, L_FR_CA, u"doivent être disputés avec des[p]Joy-Con tenus horizontalement ou des[p]manettes Pro.", u"demandent[p]une manette par personne."},
    {TEXT_CONTROLLERS, L_FR_FR, u"doivent être disputés avec des manettes[p]Joy-Con tenues horizontalement ou[p]des manettes Pro.", u"demandent une manette par personne."},
    {TEXT_CONTROLLERS, L_ES_US, u"solo podrán[p]usar controles Joy-Con sujetados[p]horizontalmente o controles Pro.", u"cada uno[p]necesitará su propio control."},
    {TEXT_CONTROLLERS, L_ES_ES, u"solo podrán jugar[p]con mandos Joy-Con en horizontal[p]o mandos Pro de Nintendo Switch.", u"cada uno[p]necesitará su propio mando."},
    {TEXT_CONTROLLERS, L_DE, u"ist das Spielen mit 5 oder[p]mehr Spielern nur möglich, wenn die[p]Joy-Con-Controller in Solo-waagerecht-[p]Griffweise verwendet oder Nintendo Switch[p]Pro Controller eingesetzt werden.", u"braucht ab 5 Spielern[p]jeder einen eigenen Controller."},
    {TEXT_CONTROLLERS, L_IT, u"Puoi giocare con 5 o più giocatori solo[p]con i controller Joy-Con in orizzontale o[p]i Nintendo Switch Pro Controller.", u"Con 5 o più giocatori serve[p]un controller per ognuno."},
    {TEXT_CONTROLLERS, L_NL, u"kan 'Luigi tegen Gooigi' alleen gespeeld[p]worden met horizontaal gehouden Joy-Con-controllers[p]of met Nintendo Switch-Pro-controllers.", u"heeft bij 'Luigi tegen Gooigi'[p]iedereen een eigen controller nodig."},
};

static size_t pc_text_length(const uint16_t *s) { size_t n = 0; while (s[n]) n++; return n; }
/* a table: its number and count, `entries` {id, place} sorted by id, the texts as UTF-16; returns how many were changed */
static int pc_texts_apply(uint32_t language, uint32_t count, const uint32_t *entries, uint16_t *texts) {
    int changed = 0;
    for (size_t k = 0; k < sizeof PC_TEXTS / sizeof PC_TEXTS[0]; k++) {
        if (PC_TEXTS[k].language != language) continue;
        uint32_t lo = 0, hi = count;
        while (lo < hi) { uint32_t m = (lo + hi) / 2; if (entries[m * 2] < PC_TEXTS[k].id) lo = m + 1; else hi = m; }
        if (lo == count || entries[lo * 2] != PC_TEXTS[k].id) continue;
        uint16_t *s = texts + entries[lo * 2 + 1];
        size_t length = pc_text_length(s), was = pc_text_length(PC_TEXTS[k].was), now = pc_text_length(PC_TEXTS[k].now);
        for (size_t at = 0; at + was <= length; at++) {
            if (memcmp(s + at, PC_TEXTS[k].was, was * 2)) continue;
            memcpy(s + at, PC_TEXTS[k].now, now * 2);
            memmove(s + at + now, s + at + was, (length - at - was + 1) * 2);
            changed++;
            break;
        }
    }
    return changed;
}
#endif
