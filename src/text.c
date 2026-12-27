#include "text.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "util.h"

const char *const lang_tags[LANG_COUNT] = {"id", "en", "zh-Hans", "zh-Hant"};
const char *const lang_names[LANG_COUNT] = {"Indonesia", "English", "简体中文", "繁體中文"};
static language current = LANG_EN;

static const char *const table[T_COUNT][LANG_COUNT] = {
    [T_ADJUST] = {"Geser waktu", "Adjust timing", "调整时间", "調整時間"},
    [T_SECONDS] = {"detik", "seconds", "秒", "秒"},
    [T_DONE] = {"Selesai", "Done", "完成", "完成"},
    [T_SONGS] = {"%d lagu", "%d songs", "%d 首歌", "%d 首歌"},
    [T_SONG1] = {"1 lagu", "1 song", "1 首歌", "1 首歌"},
    [T_NO_TITLE] = {"Tanpa judul", "Untitled", "无标题", "無標題"},
    [T_NO_ARTIST] = {"Artis tidak diketahui", "Unknown artist", "未知艺术家", "未知藝人"},
    [T_NO_ALBUM] = {"Album tanpa nama", "Unnamed album", "未命名专辑", "未命名專輯"},
    [T_PICK_WIFI] = {"Pilih Wi-Fi", "Choose Wi-Fi", "选择 Wi-Fi", "選擇 Wi-Fi"},
    [T_PICK_FILE] = {"Pilih file lirik", "Choose a lyrics file", "选择歌词文件", "選擇歌詞檔案"},
    [T_SAVED] = {"Tersimpan", "Saved", "已保存", "已儲存"},
    [T_WEAK] = {"Lemah", "Weak", "信号弱", "訊號弱"},
    [T_MATCH] = {"Cocok", "Match", "匹配", "相符"},
    [T_OPEN] = {"Terbuka", "Open", "开放", "開放"},
    [T_UNSUPPORTED] = {"Tidak didukung", "Not supported", "不支持", "不支援"},
    [T_SETTINGS] = {"Pengaturan", "Settings", "设置", "設定"},
    [T_LANGUAGE] = {"Bahasa", "Language", "语言", "語言"},
    [T_FOLLOW] = {"Ikuti sistem", "Follow system", "跟随系统", "跟隨系統"},
    [T_CHECK] = {"Cek perangkat", "Device check", "设备检查", "裝置檢查"},
    [T_EXIT] = {"Keluar", "Exit", "退出", "離開"},
    [T_JOIN] = {"Sambung", "Connect", "连接", "連線"},
    [T_SPACE] = {"spasi", "space", "空格", "空格"},
    [T_SHORT_PASSWORD] = {"Sandi 8 sampai 63 huruf", "Use 8 to 63 characters", "密码为 8 至 63 个字符", "密碼為 8 至 63 個字元"},
    [T_PASSWORD] = {"Sandi Wi-Fi", "Wi-Fi password", "Wi-Fi 密码", "Wi-Fi 密碼"},
    [T_SAVE_REPORT] = {"Simpan laporan", "Save report", "保存报告", "儲存報告"},
    [T_REPORT_SAVED] = {"Tersimpan di kartu TF", "Saved to the TF card", "已保存到 TF 卡", "已儲存到 TF 卡"},
    [T_REPORT_FAILED] = {"Kartu TF tidak bisa ditulis", "The TF card can't be written", "无法写入 TF 卡", "無法寫入 TF 卡"},
    [T_PRESS_KEYS] = {"Tekan dan tahan tiap tombol", "Press and hold each button", "请按下并按住每个按键", "請按下並按住每個按鍵"},
    [T_RESCAN] = {"Cari lagi", "Scan again", "重新搜索", "重新搜尋"},
    [T_EARLIER] = {"Sebelumnya", "Earlier", "前面的", "前面的"},
    [T_MORE] = {"Selanjutnya", "More", "更多", "更多"},
#define MESSAGE(id, a, b, c, d) [id] = a, [id + 1] = b, [id + 2] = c, [id + 3] = d
#define L(...) {__VA_ARGS__}
#define NONE {"", "", "", ""}
#define OPEN_LRC L("Buka file .lrc", "Open .lrc file", "打开 .lrc 文件", "開啟 .lrc 檔案")
#define RETRY L("Coba lagi", "Try again", "重试", "重試")
    MESSAGE(M_SEARCHING, L("Mencari lirik…", "Finding lyrics…", "正在查找歌词…", "正在尋找歌詞…"),
            L("Mencocokkan judul, artis, dan durasi.", "Matching title, artist and length.", "正在匹配歌名、艺术家和时长。", "正在比對歌名、藝人和長度。"), NONE, NONE),
    MESSAGE(M_CONNECTING, L("Menyambungkan…", "Connecting…", "正在连接…", "正在連線…"),
            L("Musik tetap berjalan.", "Your music keeps playing.", "音乐会继续播放。", "音樂會繼續播放。"), NONE, NONE),
    MESSAGE(M_OFFLINE, L("Tidak ada Wi-Fi", "No Wi-Fi", "没有 Wi-Fi", "沒有 Wi-Fi"),
            L("Sambungkan, atau buka file .lrc di kartu TF.", "Connect, or open an .lrc file on the TF card.", "可连接 Wi-Fi，或打开 TF 卡中的 .lrc 文件。", "可連接 Wi-Fi，或開啟 TF 卡中的 .lrc 檔案。"),
            L("Sambungkan Wi-Fi", "Connect to Wi-Fi", "连接 Wi-Fi", "連接 Wi-Fi"), OPEN_LRC),
    MESSAGE(M_NOT_FOUND, L("Lirik tidak ditemukan", "No lyrics found", "未找到歌词", "找不到歌詞"),
            L("Belum ada lirik yang cocok untuk lagu ini.", "Nothing matches this song yet.", "暂时没有与这首歌匹配的歌词。", "目前沒有與這首歌相符的歌詞。"), OPEN_LRC,
            L("Cari lagi", "Search again", "重新查找", "重新尋找")),
    MESSAGE(M_SERVER, L("Lirik belum bisa dimuat", "Lyrics can't load", "歌词无法加载", "歌詞無法載入"),
            L("Layanan lirik tidak merespons.", "The lyrics service isn't responding.", "歌词服务没有响应。", "歌詞服務沒有回應。"), RETRY, OPEN_LRC),
    MESSAGE(M_WIFI_FAILED, L("Wi-Fi gagal tersambung", "Wi-Fi didn't connect", "Wi-Fi 连接失败", "Wi-Fi 連線失敗"),
            L("Periksa sandi atau dekati router.", "Check the password or move closer to the router.", "请检查密码，或靠近路由器。", "請檢查密碼，或靠近路由器。"),
            L("Pilih Wi-Fi", "Choose Wi-Fi", "选择 Wi-Fi", "選擇 Wi-Fi"), OPEN_LRC),
    MESSAGE(M_BAD_LRC, L("File ini tidak bisa dipakai", "This file can't be used", "无法使用此文件", "無法使用此檔案"),
            L("Isinya bukan lirik dengan penanda waktu.", "It doesn't contain timed lyrics.", "其中没有带时间的歌词。", "其中沒有帶時間的歌詞。"),
            L("Pilih file lain", "Choose another", "选择其他文件", "選擇其他檔案"), NONE),
    MESSAGE(M_BAD_SONG, L("Lagu ini tidak bisa diputar", "This song can't be played", "无法播放这首歌", "無法播放這首歌"),
            L("Filenya mungkin rusak. Lagu lain tetap aman.", "The file may be damaged. Other songs are fine.", "文件可能已损坏，其他歌曲不受影响。", "檔案可能已損壞，其他歌曲不受影響。"),
            L("Lagu berikutnya", "Next song", "下一首", "下一首"), NONE),
    MESSAGE(M_CARD, L("Kartu TF terlepas", "TF card removed", "TF 卡已取出", "TF 卡已取出"),
            L("Pasang lagi untuk lanjut dari %s.", "Put it back to continue from %s.", "重新插入后从 %s 继续播放。", "重新插入後從 %s 繼續播放。"), NONE, NONE),
    MESSAGE(M_EMPTY, L("Belum ada lagu", "No songs yet", "还没有歌曲", "還沒有歌曲"),
            L("Salin lagu lewat PC, lalu buka lagi aplikasi ini.", "Copy songs from a PC, then open this app again.", "请用电脑把歌曲复制到 TF 卡，再打开本应用。", "請用電腦把歌曲複製到 TF 卡，再開啟本應用程式。"),
            L("Keluar", "Exit", "退出", "離開"), NONE),
    MESSAGE(M_SOUND, L("Suara belum siap", "Sound isn't ready", "声音尚未就绪", "聲音尚未就緒"),
            L("Coba siapkan suaranya sekali lagi.", "Try starting the sound again.", "歌曲没有问题，请再试一次。", "歌曲沒有問題，請再試一次。"), RETRY, NONE),
    MESSAGE(M_READING, L("Menyiapkan koleksi…", "Preparing your library…", "正在准备专辑…", "正在準備專輯…"),
            L("%d lagu ditemukan", "%d songs found", "已找到 %d 首歌", "已找到 %d 首歌"), NONE, NONE),
    MESSAGE(M_FINDING_WIFI, L("Mencari Wi-Fi…", "Looking for Wi-Fi…", "正在搜索 Wi-Fi…", "正在搜尋 Wi-Fi…"),
            L("Musik tetap berjalan.", "Your music keeps playing.", "音乐会继续播放。", "音樂會繼續播放。"), NONE, NONE),
    MESSAGE(M_NO_WIFI_NEAR, L("Tidak ada Wi-Fi di sekitar", "No Wi-Fi nearby", "附近没有 Wi-Fi", "附近沒有 Wi-Fi"),
            L("Dekati router, lalu cari lagi.", "Move closer to the router, then scan again.", "请靠近路由器后重新搜索。", "請靠近路由器後重新搜尋。"),
            L("Cari lagi", "Scan again", "重新搜索", "重新搜尋"), NONE),
    MESSAGE(M_NO_FILES, L("Belum ada file .lrc", "No .lrc files yet", "还没有 .lrc 文件", "還沒有 .lrc 檔案"),
            L("Salin ke kartu TF dengan nama yang sama seperti lagunya.", "Copy one to the TF card with the same name as the song.", "请复制到 TF 卡，并与歌曲同名。", "請複製到 TF 卡，並與歌曲同名。"),
            L("Kembali", "Back", "返回", "返回"), NONE),
};

void text_set(language lang)
{
    current = lang;
}

language text_lang(void)
{
    return current;
}

const char *text(int id)
{
    const char *s = table[id][current];
    return s ? s : "";
}

int text_match(const char *tag)
{
    char t[24];
    size_t n = 0;
    for (; tag[n] && n + 1 < sizeof(t); ++n)
        t[n] = tag[n] == '_' ? '-' : (char)tolower((unsigned char)tag[n]);
    t[n] = '\0';
    if (!strncmp(t, "zh", 2) && (t[2] == '-' || !t[2]))
        return strstr(t, "hant") || strstr(t, "-tw") || strstr(t, "-hk") || strstr(t, "-mo") ? LANG_HANT : LANG_HANS;
    if (!strncmp(t, "en", 2) && (!isalpha((unsigned char)t[2]) || !strcmp(t, "english") || !strcmp(t, "eng")))
        return LANG_EN;
    if ((!strncmp(t, "id", 2) || !strncmp(t, "in", 2)) && (t[2] == '-' || (!t[2] && n == 2)))
        return LANG_ID;
    return -1;
}

/* A setting named like "language" whose value is a language tag. Plain numbers are noted but not guessed at. */
static int read_setting(const char *path, char *report, unsigned long size)
{
    size_t length;
    char *data = read_file(path, 65536, &length);
    int result = -1;
    for (char *p = data; p && result < 0 && (p = strcasestr(p, "lang")); ++p) {
        char *v = p + 4;
        while (isalnum((unsigned char)*v) || *v == '_' || *v == '-')
            ++v;
        size_t skip = strspn(v, "\"' \t=:>");
        if (!skip || skip > 6)
            continue;
        char value[24];
        size_t n = strcspn(v + skip, "\"' \t\r\n,;<}");
        if (!n || n >= sizeof(value))
            continue;
        memcpy(value, v + skip, n);
        value[n] = '\0';
        result = text_match(value);
        size_t used = strlen(report);
        if (used + 200 < size)
            snprintf(report + used, size - used, "  %s: %.40s\n", path, value);
    }
    free(data);
    return result;
}

static int search(const char *dir, int depth, int *left, char *report, unsigned long size)
{
    DIR *d = depth < 4 ? opendir(dir) : NULL;
    int result = -1;
    struct dirent *e;
    while (d && result < 0 && *left > 0 && (e = readdir(d))) {
        char path[600];
        struct stat st;
        if (e->d_name[0] == '.' || (size_t)snprintf(path, sizeof(path), "%s/%s", dir, e->d_name) >= sizeof(path) || lstat(path, &st))
            continue;
        --*left;
        if (S_ISDIR(st.st_mode))
            result = search(path, depth + 1, left, report, size);
        else if (S_ISREG(st.st_mode) && st.st_size < 65536 &&
                 (has_ext(path, "conf") || has_ext(path, "ini") || has_ext(path, "json") || has_ext(path, "xml") || has_ext(path, "cfg") ||
                  strcasestr(e->d_name, "setting") || strcasestr(e->d_name, "lang")))
            result = read_setting(path, report, size);
    }
    if (d)
        closedir(d);
    return result;
}

int text_system(const char *const *folders, char *report, unsigned long size)
{
    int result = -1, left = 400;
    report[0] = '\0';
    for (; *folders && result < 0; ++folders)
        result = search(*folders, 0, &left, report, size);
    return result;
}
