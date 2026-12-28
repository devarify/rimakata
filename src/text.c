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
    [T_SONGS] = {"%d lagu", "%d songs", "%d 首歌", "%d 首歌"},
    [T_FIND] = {"Cari", "Search", "搜索", "搜尋"},
    [T_FIND_HINT] = {"Judul, artis, atau album", "Title, artist or album", "用字母或数字搜索歌曲", "用字母或數字搜尋歌曲"},
    [T_NO_MATCH] = {"Tidak ada yang cocok", "Nothing found", "没有找到", "沒有找到"},
    [T_CARRY_ON] = {"Lanjut otomatis", "Autoplay", "自动续播", "自動續播"},
    [T_CARRY_YES] = {"Lanjut dengan lagu sejenis", "Similar songs will follow", "播完后接着播放相似歌曲", "播完後接著播放相似歌曲"},
    [T_CARRY_NO] = {"Berhenti di akhir daftar", "Stops when the list ends", "列表播完即停止", "清單播完即停止"},
    [T_THEN_ALIKE] = {"Lalu lagu sejenis", "Then similar songs", "之后播放相似歌曲", "之後播放相似歌曲"},
    [T_HELD] = {"Pengisian dibatasi 80%", "Charging stops at 80%", "充电上限为 80%", "充電上限為 80%"},
    [T_HEAT] = {"Pengisian ditunda: suhu", "Too hot or cold to charge", "电池温度不适合充电", "電池溫度不適合充電"},
    [T_WIFI_KEPT] = {"Disimpan untuk cari lirik", "Saved for finding lyrics", "已保存，查找歌词时使用", "已儲存，尋找歌詞時使用"},
    [T_WIFI_BAD] = {"wifi.txt tidak bisa dipakai", "wifi.txt can't be used", "wifi.txt 无法使用", "wifi.txt 無法使用"},
    [T_SHIFT_SONG] = {"Untuk lagu ini", "For this song", "仅此歌曲", "僅此歌曲"},
    [T_SHIFT_FAR] = {"Untuk headphone ini", "For these headphones", "适用于此耳机", "適用於此耳機"},
    [T_LOCK] = {"Kunci layar", "Screen lock", "锁屏", "鎖定畫面"},
    [T_LOCK_OPEN] = {"Geser ke atas", "Swipe up to open", "向上滑动解锁", "向上滑動解鎖"},
    [T_PRIVACY] = {"Privasi", "Privacy", "隐私", "隱私"},
    [T_ONLINE] = {"Lirik online", "Online lyrics", "在线歌词", "線上歌詞"},
    [T_ONLINE_SENDS] = {"Kirim judul, artis, album", "Sends title, artist, album", "发送歌名、艺术家、专辑", "傳送歌名、藝人、專輯"},
    [T_DISC_WIFI] = {"Wi-Fi dari Disc", "Wi-Fi from the Disc", "使用 Disc 的 Wi-Fi", "使用 Disc 的 Wi-Fi"},
    [T_DISC_WIFI_NOTE] = {"Tak perlu ketik sandi", "No password to type", "无需再次输入密码", "不必再次輸入密碼"},
    [T_SHIFT_HINT] = {"− lebih awal, + lebih lambat", "− sooner, + later", "− 提前，+ 延后", "− 提前，+ 延後"},
    [T_CHARGE] = {"Isi baterai", "Charge battery", "给电池充电", "為電池充電"},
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
    [T_COLOR] = {"Warna menu", "Menu colour", "菜单颜色", "選單顏色"},
    [T_COLORS] = {"Koral", "Coral", "珊瑚", "珊瑚"},
    [T_COLORS + 1] = {"Jingga", "Tangerine", "橘橙", "橘橙"},
    [T_COLORS + 2] = {"Madu", "Honey", "蜂蜜", "蜂蜜"},
    [T_COLORS + 3] = {"Limau", "Lime", "青柠", "青檸"},
    [T_COLORS + 4] = {"Mint", "Mint", "薄荷", "薄荷"},
    [T_COLORS + 5] = {"Langit", "Sky", "天蓝", "天藍"},
    [T_COLORS + 6] = {"Lavender", "Lavender", "薰衣草", "薰衣草"},
    [T_COLORS + 7] = {"Perak", "Silver", "银白", "銀白"},
    [T_FOLLOW] = {"Ikuti sistem", "Follow system", "跟随系统", "跟隨系統"},
    [T_CHECK] = {"Cek perangkat", "Device check", "设备检查", "裝置檢查"},
    [T_EXIT] = {"Keluar ke player Disc", "Back to Disc player", "返回 Disc 播放器", "返回 Disc 播放器"},
    [T_JOIN] = {"Sambung", "Connect", "连接", "連線"},
    [T_SHORT_PASSWORD] = {"Sandi 8 sampai 63 karakter", "Use 8 to 63 characters", "密码为 8 至 63 个字符", "密碼為 8 至 63 個字元"},
    [T_PASSWORD] = {"Sandi Wi-Fi", "Wi-Fi password", "Wi-Fi 密码", "Wi-Fi 密碼"},
    [T_SAVE_REPORT] = {"Simpan laporan", "Save report", "保存报告", "儲存報告"},
    [T_REPORT_SAVED] = {"Tersimpan di kartu TF", "Saved to the TF card", "已保存到 TF 卡", "已儲存到 TF 卡"},
    [T_CAREFUL] = {"Dibuka dengan mode aman", "Opened in safe mode", "已用安全模式打开", "已用安全模式開啟"},
    [T_SONG_INFO] = {"Info lagu", "Song info", "歌曲信息", "歌曲資訊"},
    [T_SHARE] = {"Bagikan", "Share", "分享", "分享"},
    [T_SHARE_MORE] = {"Geser: kartu lain", "Swipe: other cards", "左右滑动切换卡片", "左右滑動切換卡片"},
    [T_SHARE_ROWS] = {"Geser naik: baris lain", "Swipe up: other lines", "上滑切换歌词", "上滑切換歌詞"},
    [T_QUALITY_LOSSY] = {"Lossy", "Lossy", "有损", "有損"},
    [T_QUALITY_CD] = {"Lossless, setara CD", "Lossless, CD quality", "无损 CD 音质", "無損 CD 音質"},
    [T_QUALITY_LOSSLESS] = {"Lossless", "Lossless", "无损", "無損"},
    [T_QUALITY_HIRES] = {"Lossless, Hi-Res", "Lossless, Hi-Res", "无损 Hi-Res", "無損 Hi-Res"},
    [T_DEPTH] = {"Bit depth", "Bit depth", "位深", "位元深度"},
    [T_RATE] = {"Sample rate", "Sample rate", "采样率", "取樣率"},
    [T_BITRATE] = {"Bitrate", "Bitrate", "比特率", "位元率"},
    [T_CHANNELS] = {"Kanal", "Channels", "声道", "聲道"},
    [T_COMPRESSION] = {"Rasio kompresi", "Compression", "压缩率", "壓縮率"},
    [T_LENGTH] = {"Durasi", "Length", "时长", "時長"},
    [T_SIZE] = {"Ukuran file", "File size", "文件大小", "檔案大小"},
    [T_OUTPUT] = {"Keluaran", "Output", "输出", "輸出"},
    [T_CHANGED] = {"Pemrosesan", "Processing", "处理", "處理"},
    [T_UNCHANGED] = {"Tidak ada", "None", "无", "無"},
    [T_AVERAGE] = {"rata-rata", "average", "平均", "平均"},
    [T_REPORT_FAILED] = {"Kartu TF tidak bisa ditulis", "Can't write to the TF card", "无法写入 TF 卡", "無法寫入 TF 卡"},
    [T_PRESS_KEYS] = {"Tekan dan tahan tiap tombol, kecuali tombol daya", "Press and hold each button except power", "请按住每个按键（电源键除外）", "請按住每個按鍵（電源鍵除外）"},
    [T_RESCAN] = {"Cari lagi", "Scan again", "重新搜索", "重新搜尋"},
    [T_LIKED] = {"Disukai", "Liked", "喜欢", "喜歡"},
    [T_PLAYLISTS] = {"Playlist", "Playlists", "歌单", "歌單"},
    [T_ALBUMS] = {"Album", "Albums", "专辑", "專輯"},
    [T_ARTISTS] = {"Artis", "Artists", "艺术家", "藝人"},
    [T_GENRES] = {"Genre", "Genres", "流派", "曲風"},
    [T_ALL_SONGS] = {"Lagu", "Songs", "歌曲", "歌曲"},
    [T_QUEUE] = {"Antrean", "Queue", "播放队列", "播放佇列"},
    [T_LIKE] = {"Suka", "Like", "喜欢", "喜歡"},
    [T_UNLIKE] = {"Batal suka", "Unlike", "取消喜欢", "取消喜歡"},
    [T_PLAY_NEXT] = {"Putar setelah ini", "Play next", "下一首播放", "下一首播放"},
    [T_ADD_LIST] = {"Tambah ke playlist", "Add to playlist", "添加到歌单", "加入歌單"},
    [T_REMOVE_LIST] = {"Keluarkan dari playlist", "Remove from playlist", "从歌单移除", "從歌單移除"},
    [T_GO_ALBUM] = {"Buka album", "Go to album", "查看专辑", "查看專輯"},
    [T_GO_ARTIST] = {"Buka artis", "Go to artist", "查看艺术家", "查看藝人"},
    [T_LYRICS_FILE] = {"Pilih file lirik", "Choose a lyrics file", "选择歌词文件", "選擇歌詞檔案"},
    [T_NEW_LIST] = {"Playlist baru", "New playlist", "新建歌单", "新增歌單"},
    [T_LIST_NAME] = {"Nama playlist", "Playlist name", "歌单名称", "歌單名稱"},
    [T_SAVE] = {"Simpan", "Save", "保存", "儲存"},
    [T_DELETE_LIST] = {"Hapus playlist", "Delete playlist", "删除歌单", "刪除歌單"},
    [T_ADDED] = {"Masuk ke %s", "Added to %s", "已添加到 %s", "已加入 %s"},
    [T_LIKED_NOW] = {"Masuk ke Disukai", "Added to Liked", "已添加到喜欢", "已加入喜歡"},
    [T_UNLIKED_NOW] = {"Keluar dari Disukai", "Removed from Liked", "已取消喜欢", "已取消喜歡"},
    [T_NEXT_NOW] = {"Diputar setelah ini", "Playing next", "将在下一首播放", "將在下一首播放"},
    [T_REMOVED] = {"Sudah dikeluarkan", "Removed", "已移除", "已移除"},
    [T_NO_GENRE] = {"Tanpa genre", "No genre", "无流派", "無曲風"},
    [T_SHUFFLE_ON] = {"Acak menyala", "Shuffle on", "随机播放", "隨機播放"},
    [T_SHUFFLE_OFF] = {"Acak mati", "Shuffle off", "顺序播放", "順序播放"},
    [T_REPEAT_OFF] = {"Ulangi mati", "Repeat off", "关闭循环", "關閉循環"},
    [T_REPEAT_ALL] = {"Ulangi semua", "Repeat all", "列表循环", "清單循環"},
    [T_REPEAT_ONE] = {"Ulangi lagu ini", "Repeat this song", "单曲循环", "單曲循環"},
    [T_OFF] = {"Mati", "Off", "关闭", "關閉"},
    [T_ON] = {"Nyala", "On", "开启", "開啟"},
    [T_STARTING] = {"Menyalakan…", "Starting…", "正在开启…", "正在開啟…"},
    [T_FIND_DEVICES] = {"Cari perangkat", "Find devices", "搜索设备", "搜尋裝置"},
    [T_FINDING] = {"Mencari…", "Searching…", "正在搜索…", "正在搜尋…"},
    [T_CONNECTING] = {"Menyambungkan…", "Connecting…", "正在连接…", "正在連線…"},
    [T_CONNECTED] = {"Tersambung", "Connected", "已连接", "已連線"},
    [T_BT_FAILED] = {"Bluetooth gagal menyala", "Bluetooth didn't start", "蓝牙无法开启", "藍牙無法開啟"},
    [T_BT_NO_LINK] = {"Gagal tersambung", "Couldn't connect", "连接失败", "連線失敗"},
    [T_BT_LOST] = {"Bluetooth terputus", "Bluetooth disconnected", "蓝牙已断开", "藍牙已中斷"},
    [T_USB_LOST] = {"DAC USB terputus", "USB DAC disconnected", "USB DAC 已断开", "USB DAC 已中斷"},
    [T_USB_NONE] = {"Belum terbaca", "Not found yet", "未检测到", "未偵測到"},
    [T_FROM_DISC] = {"Setelan dari Disc", "From the Disc", "来自 Disc 的设置", "來自 Disc 的設定"},
    [T_CHANGE_ON_DISC] = {"Ubah di Settings milik Disc", "Change these in Disc Settings", "请在 Disc 的设置中修改", "請在 Disc 的設定中修改"},
    [T_BATTERY_LOW] = {"Baterai tinggal %d%%", "Battery at %d%%", "电量剩余 %d%%", "電量剩餘 %d%%"},
    [T_NAP] = {"Timer tidur", "Sleep timer", "睡眠定时", "睡眠定時"},
    [T_NAP_END] = {"Akhir lagu ini", "End of this song", "播完本曲", "播完本曲"},
    [T_NAP_MINUTES] = {"%d mnt", "%d min", "%d 分钟", "%d 分鐘"},
    [T_NAP_SET] = {"Berhenti dalam %d mnt", "Stops in %d min", "%d 分钟后停止", "%d 分鐘後停止"},
    [T_NAP_AFTER] = {"Berhenti setelah lagu ini", "Stops after this song", "播完本曲后停止", "播完本曲後停止"},
    [T_NAP_OFF] = {"Timer tidur mati", "Sleep timer off", "已关闭睡眠定时", "已關閉睡眠定時"},
    [T_EARS] = {"Jaga telinga", "Hearing care", "听力保护", "聽力保護"},
    [T_EARS_REST] = {"Ingatkan istirahat", "Break reminder", "休息提醒", "休息提醒"},
    [T_EARS_USB] = {"Jaga volume USB", "USB volume guard", "USB 音量保护", "USB 音量保護"},
    [T_EARS_TIME] = {"Mendengarkan %d mnt", "Listening for %d min", "已聆听 %d 分钟", "已聆聽 %d 分鐘"},
    [T_EARS_NOW] = {"Istirahatkan telinga dulu", "Give your ears a break", "让耳朵休息一下", "讓耳朵休息一下"},
    [T_NAP_DONE] = {"Timer tidur selesai", "Sleep timer ended", "睡眠定时结束", "睡眠定時結束"},
    [T_LIKE_DISC] = {"Ikuti Disc", "Same as the Disc", "跟随 Disc", "跟隨 Disc"},
    [T_ALIKE] = {"Mirip", "Similar", "近似", "近似"},
    [T_ALIKE_NOTE] = {"Mirip: kurva buatan Rimakata", "Similar: Rimakata's own curve", "近似：Rimakata 自制曲线", "近似：Rimakata 自製曲線"},
    [T_EQ] = {"Equalizer", "Equalizer", "均衡器", "等化器"},
    [T_BALANCE] = {"Balance", "Balance", "声道平衡", "聲道平衡"},
    [T_CENTER] = {"Tengah", "Centre", "居中", "置中"},
    [T_FILTER] = {"Filter DAC", "DAC filter", "DAC 滤波", "DAC 濾波"},
    [T_MAX_VOLUME] = {"Volume maks.", "Max volume", "最大音量", "最大音量"},
    [T_KEY_ONCE] = {"Tombol +/− ditekan", "Press +/−", "单按 +/−", "單按 +/−"},
    [T_KEY_TWICE] = {"Ditekan 2 kali", "Press twice", "双击 +/−", "按兩下 +/−"},
    [T_KEY_HOLD] = {"Ditahan", "Hold", "长按 +/−", "長按 +/−"},
    [T_KEY_SONG] = {"Ganti lagu", "Change song", "切换歌曲", "切換歌曲"},
    [T_KEY_VOLUME] = {"Volume", "Volume", "音量", "音量"},
    [T_UNKNOWN_CURVE] = {"Tidak terbaca", "Can't be read", "无法读取", "無法讀取"},
    [T_PURE_MODE] = {"Keluar, lalu di Disc pilih Settings, Working Mode, Pure Music. Setelah itu buka lagi Rimakata.", "Leave, then choose Settings, Working Mode, Pure Music on the Disc and open Rimakata again.", "请退出，在 Disc 的设置中把工作模式设为本地播放，然后重新打开 Rimakata。", "請離開，在 Disc 的設定中把工作模式設為本機播放，然後重新開啟 Rimakata。"},
    [T_SECOND] = {"%s dtk", "%s s", "%s 秒", "%s 秒"},
#define MESSAGE(id, a, b, c, d) [id] = a, [id + 1] = b, [id + 2] = c, [id + 3] = d
#define L(...) {__VA_ARGS__}
#define NONE {"", "", "", ""}
#define OPEN_LRC L("Buka file .lrc", "Open .lrc file", "打开 .lrc 文件", "開啟 .lrc 檔案")
#define RETRY L("Coba lagi", "Try again", "重试", "重試")
#define CANCEL L("Batal", "Cancel", "取消", "取消")
#define CHARGE L("Isi baterai", "Charge battery", "给电池充电", "為電池充電")
    MESSAGE(M_SEARCHING, L("Mencari lirik…", "Finding lyrics…", "正在查找歌词…", "正在尋找歌詞…"),
            L("Mencocokkan judul, artis, dan durasi.", "Matching title, artist and length.", "正在匹配歌名、艺术家和时长。", "正在比對歌名、藝人和長度。"), NONE, NONE),
    MESSAGE(M_CONNECTING, L("Menyambungkan…", "Connecting…", "正在连接…", "正在連線…"),
            L("Musik tetap berjalan.", "Your music keeps playing.", "音乐会继续播放。", "音樂會繼續播放。"), NONE, NONE),
    MESSAGE(M_OFFLINE, L("Tidak ada Wi-Fi", "No Wi-Fi", "没有 Wi-Fi", "沒有 Wi-Fi"),
            L("Sambungkan, atau buka file .lrc di kartu TF.", "Connect, or open an .lrc file on the TF card.", "可连接 Wi-Fi，或打开 TF 卡中的 .lrc 文件。", "可連接 Wi-Fi，或開啟 TF 卡中的 .lrc 檔案。"),
            L("Sambungkan Wi-Fi", "Connect to Wi-Fi", "连接 Wi-Fi", "連接 Wi-Fi"), OPEN_LRC),
    MESSAGE(M_ONLINE_OFF, L("Lirik online mati", "Online lyrics are off", "在线歌词已关闭", "線上歌詞已關閉"),
            L("Rimakata tidak memakai internet.", "Rimakata doesn't use the internet.", "Rimakata 不会使用网络。", "Rimakata 不會使用網路。"),
            L("Nyalakan", "Turn on", "开启", "開啟"), OPEN_LRC),
    MESSAGE(M_NOT_FOUND, L("Lirik tidak ditemukan", "No lyrics found", "未找到歌词", "找不到歌詞"),
            L("Belum ada lirik yang cocok untuk lagu ini.", "Nothing matches this song yet.", "暂时没有与这首歌匹配的歌词。", "目前沒有與這首歌相符的歌詞。"), OPEN_LRC,
            L("Cari lagi", "Search again", "重新查找", "重新尋找")),
    MESSAGE(M_SERVER, L("Lirik belum bisa dimuat", "Lyrics can't load", "歌词无法加载", "歌詞無法載入"),
            L("Layanan lirik tidak merespons.", "The lyrics service isn't responding.", "歌词服务没有响应。", "歌詞服務沒有回應。"), RETRY, OPEN_LRC),
    MESSAGE(M_WIFI_FAILED, L("Wi-Fi gagal tersambung", "Wi-Fi didn't connect", "Wi-Fi 连接失败", "Wi-Fi 連線失敗"),
            L("Periksa sandi atau dekati router.", "Check the password or move closer to the router.", "请检查密码，或靠近路由器。", "請檢查密碼，或靠近路由器。"),
            RETRY, L("Pilih Wi-Fi", "Choose Wi-Fi", "选择 Wi-Fi", "選擇 Wi-Fi")),
    MESSAGE(M_BAD_LRC, L("File ini tidak bisa dipakai", "This file can't be used", "无法使用此文件", "無法使用此檔案"),
            L("Isinya bukan lirik dengan penanda waktu.", "It doesn't contain timed lyrics.", "其中没有带时间的歌词。", "其中沒有帶時間的歌詞。"),
            L("Pilih file lain", "Choose another", "选择其他文件", "選擇其他檔案"), NONE),
    MESSAGE(M_BAD_SONG, L("Lagu ini tidak bisa diputar", "This song can't be played", "无法播放这首歌", "無法播放這首歌"),
            L("Filenya mungkin rusak. Lagu lain tetap aman.", "The file may be damaged. Other songs are fine.", "文件可能已损坏，其他歌曲不受影响。", "檔案可能已損壞，其他歌曲不受影響。"),
            L("Lagu berikutnya", "Next song", "下一首", "下一首"), NONE),
    MESSAGE(M_CARD, L("Kartu TF terlepas", "TF card removed", "TF 卡已取出", "TF 卡已取出"),
            L("Pasang lagi untuk lanjut dari %s.", "Put it back to continue from %s.", "重新插入后从 %s 继续播放。", "重新插入後從 %s 繼續播放。"), NONE, NONE),
    MESSAGE(M_EMPTY, L("Belum ada lagu", "No songs yet", "还没有歌曲", "還沒有歌曲"),
            L("Salin lagu ke kartu TF lewat komputer, lalu buka lagi Rimakata.", "Copy songs to the TF card, then open Rimakata again.", "请用电脑把歌曲复制到 TF 卡，再打开 Rimakata。", "請用電腦把歌曲複製到 TF 卡，再開啟 Rimakata。"),
            L("Keluar", "Exit", "退出", "離開"), NONE),
    MESSAGE(M_SOUND, L("Suara belum siap", "Sound isn't ready", "声音尚未就绪", "聲音尚未就緒"),
            L("Lagunya tidak rusak. Coba sekali lagi.", "The song is fine. Please try again.", "歌曲没有问题，请再试一次。", "歌曲沒有問題，請再試一次。"), RETRY, NONE),
    MESSAGE(M_READING, L("Menyiapkan koleksi…", "Preparing your library…", "正在准备音乐库…", "正在準備音樂庫…"),
            L("%d lagu ditemukan", "%d songs found", "已找到 %d 首歌", "已找到 %d 首歌"), NONE, NONE),
    MESSAGE(M_FINDING_WIFI, L("Mencari Wi-Fi…", "Looking for Wi-Fi…", "正在搜索 Wi-Fi…", "正在搜尋 Wi-Fi…"),
            L("Musik tetap berjalan.", "Your music keeps playing.", "音乐会继续播放。", "音樂會繼續播放。"), NONE, NONE),
    MESSAGE(M_NO_WIFI_NEAR, L("Tidak ada Wi-Fi di sekitar", "No Wi-Fi nearby", "附近没有 Wi-Fi", "附近沒有 Wi-Fi"),
            L("Dekati router, lalu cari lagi.", "Move closer to the router, then scan again.", "请靠近路由器后重新搜索。", "請靠近路由器後重新搜尋。"),
            L("Cari lagi", "Scan again", "重新搜索", "重新搜尋"), NONE),
    MESSAGE(M_NO_FILES, L("Belum ada file .lrc", "No .lrc files yet", "还没有 .lrc 文件", "還沒有 .lrc 檔案"),
            L("Salin ke kartu TF dengan nama yang sama seperti lagunya.", "Copy one to the TF card with the same name as the song.", "请复制到 TF 卡，并与歌曲同名。", "請複製到 TF 卡，並與歌曲同名。"),
            L("Kembali", "Back", "返回", "返回"), NONE),
    MESSAGE(M_NO_LIKES, L("Belum ada yang disukai", "Nothing liked yet", "还没有喜欢的歌曲", "還沒有喜歡的歌曲"),
            L("Ketuk hati di layar putar untuk menyimpan lagu di sini.", "Tap the heart on the player to keep a song here.", "在播放页面点按爱心即可收藏。", "在播放畫面點一下愛心即可收藏。"), NONE, NONE),
    MESSAGE(M_EMPTY_LIST, L("Playlist masih kosong", "This playlist is empty", "歌单是空的", "歌單是空的"),
            L("Tekan lama sebuah lagu, lalu pilih Tambah ke playlist.", "Hold a song, then choose Add to playlist.", "长按歌曲，然后选择添加到歌单。", "長按歌曲，然後選擇加入歌單。"),
            NONE, L("Hapus playlist", "Delete playlist", "删除歌单", "刪除歌單")),
    MESSAGE(M_DELETE, L("Hapus playlist ini?", "Delete this playlist?", "删除此歌单？", "刪除此歌單？"),
            L("Lagunya tetap ada di kartu.", "The songs stay on the card.", "歌曲仍会保留在卡中。", "歌曲仍會保留在卡中。"),
            L("Hapus", "Delete", "删除", "刪除"), CANCEL),
    MESSAGE(M_USB_OFF, L("USB Audio belum aktif", "USB Audio is off", "USB Audio 未开启", "USB Audio 未開啟"),
            L("Keluar, lalu di Disc pilih Settings, Working Mode, USB Audio. Setelah itu buka lagi Rimakata.", "Leave, then choose Settings, Working Mode, USB Audio on the Disc and open Rimakata again.",
              "请退出，在 Disc 的设置中把工作模式设为 USB Audio，然后重新打开 Rimakata。", "請離開，在 Disc 的設定中把工作模式設為 USB Audio，然後重新開啟 Rimakata。"), NONE, NONE),
    MESSAGE(M_USB_AGAIN, L("Instal ulang untuk USB", "Install again for USB", "请为 USB 重新安装", "請為 USB 重新安裝"),
            L("Keluar, buka Browse files, lalu ketuk app.json milik Rimakata sekali lagi.", "Leave, open Browse files and tap Rimakata's app.json once more.",
              "请退出，打开文件浏览器，再次点按 Rimakata 的 app.json。", "請離開，開啟檔案瀏覽器，再次點按 Rimakata 的 app.json。"), NONE, NONE),
    MESSAGE(M_USB_NONE, L("DAC USB belum terbaca", "USB DAC not found yet", "未检测到 USB DAC", "未偵測到 USB DAC"),
            L("Pilih mode USB DAC di alat itu. Masih belum? Keluar, putar lagu di player Disc sampai terdengar, lalu buka Rimakata lagi.",
              "Set the other device to USB DAC mode. Still nothing? Leave, play a song in the Disc's player until you hear it, then open Rimakata again.",
              "请将设备设为 USB DAC 模式。若仍无效，请退出，先用 Disc 播放器播放到有声音，再打开 Rimakata。", "請將裝置設為 USB DAC 模式。若仍無效，請離開，先用 Disc 播放器播放到有聲音，再開啟 Rimakata。"), NONE, CHARGE),
    MESSAGE(M_USB_CHARGE, L("Siap mengisi baterai", "Ready to charge", "可以充电了", "可以充電了"),
            L("Colokkan pengisi daya ke Disc.", "Plug a charger into the Disc.", "请给 Disc 接上充电器。", "請為 Disc 接上充電器。"), NONE, NONE),
    MESSAGE(M_USB_CHARGING, L("Baterai sedang diisi", "Charging", "正在充电", "正在充電"),
            L("Untuk memakai DAC lagi: cabut pengisi daya, keluar, putar dulu lewat player Disc, lalu buka Rimakata lagi.",
              "To use a DAC again: unplug the charger, leave, play a song in the Disc's player, then open Rimakata again.",
              "要再次使用 DAC：请拔下充电器并退出，先用 Disc 播放器播放，再打开 Rimakata。", "要再次使用 DAC：請拔下充電器並離開，先用 Disc 播放器播放，再開啟 Rimakata。"), NONE, NONE),
    MESSAGE(M_CHARGE_ASK, L("Isi baterai sekarang?", "Charge the battery now?", "现在充电？", "現在充電？"),
            L("DAC USB baru bisa dipakai lagi setelah Rimakata dibuka ulang.", "A USB DAC won't work again until you reopen Rimakata.", "重新打开 Rimakata 之前，将无法使用 USB DAC。", "重新開啟 Rimakata 之前，將無法使用 USB DAC。"), CHARGE, CANCEL),
    MESSAGE(M_USB_ON, L("DAC USB tersambung", "USB DAC connected", "USB DAC 已连接", "USB DAC 已連接"),
            L("%s\nUntuk suara utuh, kecilkan dulu volume DAC, lalu pakai volume 100 tanpa equalizer.", "%s\nFor unchanged sound, turn the DAC down first, then use volume 100 without equalizer.",
              "%s\n若要原样输出，请先调低 DAC 音量，再将音量设为 100 并关闭均衡器。", "%s\n若要原樣輸出，請先調低 DAC 音量，再將音量設為 100 並關閉等化器。"), NONE, NONE),
    MESSAGE(M_LOUD, L("Kecilkan dulu volume DAC", "Turn the DAC down first", "请先调低 DAC 音量", "請先調低 DAC 音量"),
            L("Rimakata tidak tahu volume DAC. Di atas 40, suaranya bisa terlalu keras untuk telinga.", "Rimakata can't see the DAC's volume. Above 40 it may be too loud for your ears.",
              "Rimakata 无法得知 DAC 的音量。超过 40 时，声音可能过大而伤耳。", "Rimakata 無法得知 DAC 的音量。超過 40 時，聲音可能過大而傷耳。"),
            L("Sudah, lanjut", "Done, go on", "已调低，继续", "已調低，繼續"), L("Tetap di 40", "Stay at 40", "保持 40", "保持 40")),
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

int text_system(int number)
{
    /* The numbers the Disc uses. The languages Rimakata doesn't speak get English. */
    static const language numbers[] = {LANG_HANS, LANG_HANT, LANG_EN};
    return number >= 0 && number < 3 ? (int)numbers[number] : number >= 0 && number < 30 ? LANG_EN : -1;
}
