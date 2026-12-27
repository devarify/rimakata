"""The databases of the Disc's own player, as the notes about its firmware describe them. make_stock.py folder music [NAME=value ...]"""
import json, os, sqlite3, sys
out, music = sys.argv[1:3]
settings = dict(ID=1, LANGUAGE=2, VOLUME=60, MAX_VOL=120, WORK_MODE=0, EQ_TYPE=11, FILTER_TYPE=3, DRE_STATUS=1, BALANCE_VOL=0x0104, KEY_SINGLE_CLICK_SLE=1, KEY_DOUBLE_CLICK_SLE=0, KEY_LONG_PRESS_SLE=1, WIFI_NAME="rahasia rumah")
settings.update((k, int(v)) for k, v in (a.split("=") for a in sys.argv[3:]))
for name in ("sysconfig.db", "song.db"):
    if os.path.exists(f"{out}/{name}"): os.remove(f"{out}/{name}")
db = sqlite3.connect(f"{out}/sysconfig.db")
db.execute(f"CREATE TABLE SYSCONFIG ({', '.join(settings)})"); db.execute(f"INSERT INTO SYSCONFIG VALUES ({', '.join('?' * len(settings))})", list(settings.values())); db.commit()
db = sqlite3.connect(f"{out}/song.db")
db.execute("CREATE TABLE MY_LOVE (ID INTEGER PRIMARY KEY, PATH, NAME, TITLE, TRACK)")
db.execute("CREATE TABLE PLAYLIST_INFO (ID INTEGER PRIMARY KEY AUTOINCREMENT, NAME TEXT, ADD_TIME INT8)")
db.execute("CREATE TABLE CUSTOM_PLAYLIST (ID INTEGER PRIMARY KEY, PLAYLIST_ID, PATH, NAME, TRACK)")
db.execute("CREATE TABLE PEQ (ID INTEGER PRIMARY KEY, STYLE_NAME, MASTER_GAIN REAL, PARAMS_JSON, STYLE_PRESET INT)")
db.execute("INSERT INTO MY_LOVE (PATH) VALUES (?)", (f"{music}/Senja/02 Lantai Dua.flac",)); db.execute("INSERT INTO MY_LOVE (PATH) VALUES ('/tidak/ada.flac')")
db.execute("INSERT INTO PLAYLIST_INFO (NAME) VALUES ('Perjalanan')"); db.execute("INSERT INTO PLAYLIST_INFO (NAME) VALUES ('../jahat')")
for i, p in ((1, "Teduh/01 Pasang"), (1, "Kawan/02 Debu"), (2, "Kawan/02 Debu")): db.execute("INSERT INTO CUSTOM_PLAYLIST (PLAYLIST_ID, PATH) VALUES (?, ?)", (i, f"{music}/{p}.flac"))
bands = [dict(filterType=0, frequency=f, position=i, gain="6.0" if f == 1000 else "0.0", qValue="0.7") for i, f in enumerate((32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000))]
db.execute("INSERT INTO PEQ VALUES (1, 'USER1', -3.0, ?, 11)", (json.dumps(bands),)); db.execute("INSERT INTO PEQ VALUES (2, 'x', 0, '(null)', 160)"); db.execute("INSERT INTO PEQ VALUES (3, 'rusak', 'abc', '[{\"frequency\":\"x\"},5,{\"frequency\":100,\"gain\":\"1e999\",\"qValue\":-4}]', 12)"); db.commit()
