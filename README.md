# M5StickS3_GP2Y0E03

GP2Y0E03 の動作テスト用。

## 実測結果サマリ (2026-08 追記)

M5StickS3_TOF リポジトリの波紋シンセで実測した結論:

- レジスタ最速設定（`0xA8=0x00` 積算1回、`0x3F=0x3x` 中央値1、連続測定）において、
  生レジスタ値の変化レートは **ピーク約340Hz、実用250〜300Hz**（800Hzポーリングで計測）
- アプリケーションノート表16の「測定時間 約1.9ms」(約526Hz) はベストケースで、
  実機はその約6割で頭打ち。**レジスタ設定ではこれ以上高速化できない**
- 静止ターゲットでは測距ノイズが1LSB(0.156mm)未満のとき同値が続くため、
  変化カウントは約200Hzまで低下する（実更新はそれより多い）
- 電源投入シーケンスに注意: 配線後に電源再投入しないと測定コアが動かず、
  I2C応答はあるのに距離が常に最大値(raw=0xFFF)+アナログ出力ほぼ0Vになる事例を確認

目的:
- GP2Y0E03 を `I2C` と `アナログ` の両方で読む
- 可能な限り高精度かつ高サンプリングレートで取得する
- M5StickS3 側の配線条件と、GP2Y0E03 側の設定条件を残す

## 参照PDF / Web

この README に保存しておく参照先:
- GP2Y0E03 datasheet: <https://akizukidenshi.com/goodsaffix/gp2y0e03_e.pdf>
- GP2Y0E02 application note: <https://akizukidenshi.com/goodsaffix/GP2Y0E02_an_20180829.pdf>
- M5StickS3 docs: <https://docs.m5stack.com/en/core/M5StickS3>
- M5StickS3 schematic: <https://m5stack.oss-cn-shenzhen.aliyuncs.com/resource/docs/products/core/M5StickS3/schematic/StickS3%20Sch.pdf>
- GP2Y0E03 product page: <https://akizukidenshi.com/catalog/g/g116739/>

## 重要な前提

GP2Y0E03 は `I2C` と `アナログ出力` の両方を持つ距離センサ。

ただし電源系は少し癖がある:
- `VDD`: 2.7V から 5.5V
- `VIN(IO)`: 1.8V から 3.3V
- `GPIO1`, `SCL`, `SDA` は `VIN(IO)` 系のロジック

つまり:
- `VDD` は 5V でも動く
- しかし `VIN(IO)` と I2C ロジックは 3.3V 以下にする必要がある
- M5StickS3 の Grove 4pin は `GND / 5V / G9 / G10` なので、そのままでは `3.3V` が出ていない

安全第一なら:
- センサの `VDD` も `VIN(IO)` も `3.3V` にそろえる
- `3.3V` は M5StickS3 の `Hat2.0 Bus` の `3V3_L2` を使う

## センサ側ケーブル色と信号

Akizuki の商品ページには GP2Y0E03 用ハーネスの色順が
`赤 白 黒 橙 紫 緑 黄`
として載っている。

GP2Y0E03 datasheet の 1 番から 7 番ピン機能と組み合わせると、ケーブル色は次の対応と見てよい。
これは商品ページのケーブル色順と datasheet のピン番号からの推定。

| ピン | ケーブル色 | 信号 | 用途 |
| --- | --- | --- | --- |
| 1 | 赤 | VDD | センサ電源 |
| 2 | 白 | Vout(A) | アナログ距離出力 |
| 3 | 黒 | GND | GND |
| 4 | 橙 | VIN(IO) | I/O ロジック電源 |
| 5 | 紫 | GPIO1 | 動作モード制御 / standby 制御 |
| 6 | 緑 | SCL | I2C clock |
| 7 | 黄 | SDA | I2C data |

## M5StickS3 側の使える端子

### Grove 4pin

M5StickS3 の Grove 4pin は次の並び:
- `GND`
- `5V`
- `G9`
- `G10`

使い方:
- `G9`, `G10` は GPIO として使える
- `G9`, `G10` は ADC1 なのでアナログ入力にも使いやすい
- `G9`, `G10` を I2C に割り当ててもよい
- ただし Grove の赤線は `5V` であり `3.3V` ではない

注意:
- M5StickS3 の外部 `5V` はソフトで有効化が必要な場合がある
- そのため Grove の `5V` 給電を使うときは初期化手順も確認する

### Hat2.0 Bus

M5StickS3 の Hat2.0 Bus には:
- `GND`
- `5V`
- `3V3_L2`
- `G2`, `G3`, `G4`, `G5`, `G6`, `G7`, `G8`, `G43`, `G44`

が出ている。

使い方のおすすめ:
- `3V3_L2` を GP2Y0E03 の `VDD` と `VIN(IO)` に使う
- `GPIO1` も `3V3_L2` へプルアップまたは直結で active 固定にする
- `G9/G10` を I2C に使う
- アナログ出力 `Vout(A)` は Hat2.0 Bus 側の ADC1 ピンか Grove 側の `G9/G10` のどちらかに入れる

## 推奨配線

結論:
- `Hat2.0 Bus` だけで配線可能
- `I2C` と `アナログ` はピン重複なしで同時使用可能
- このプロジェクトでは Grove ではなく `Hat2.0 Bus 完結` を第一候補とする

## 動作実績のある簡易配線

ユーザー実績として、次の簡易配線で動作した。

| センサ側 | GROVE側 |
| --- | --- |
| 赤 | 赤 |
| 白 | 白 |
| 黒 | 黒 |
| 橙 | 赤 |
| 紫 | 赤 |

この配線の意味:
- `赤(VDD)` を電源へ接続
- `橙(VIN(IO))` も同じ電源へ接続
- `紫(GPIO1)` も同じ電源へ接続して High 固定
- `白(Vout(A))` を信号線へ接続
- `黒(GND)` を GND へ接続

補足:
- 実績としては動作している
- ただし datasheet 上は `VIN(IO)` は `1.8V-3.3V` 定格
- M5StickS3 の Grove 赤線は通常 `5V` 扱いなので、仕様上はこの接続を常用前提の推奨配線にはしない
- 長期運用や再現性重視では、`VDD/VIN(IO)/GPIO1` を `3.3V` にそろえる配線を推奨する

### 1. 一番安全で扱いやすい配線

センサを `3.3V` 動作にそろえる。

| GP2Y0E03 | M5StickS3 | 備考 |
| --- | --- | --- |
| 赤 / VDD | `3V3_L2` | 3.3V 駆動 |
| 白 / Vout(A) | `G8` | アナログ入力専用として使用 |
| 黒 / GND | `GND` | 共通 GND |
| 橙 / VIN(IO) | `3V3_L2` | 3.3V 必須 |
| 紫 / GPIO1 | `3V3_L2` | active 固定。ソフト standby を使う場合も基本 High 前提 |
| 緑 / SCL | `G44` | I2C SCL |
| 黄 / SDA | `G43` | I2C SDA |

具体例:
- `SCL = G44`
- `SDA = G43`
- `Vout(A) = G8`

この構成だと:
- I2C とアナログを同時に読める
- 3.3V 系で完結する
- ロジック電圧の食い違いを避けられる
- すべて `Hat2.0 Bus` だけで配線できる
- I2C とアナログで GPIO の重複がない

### 2. Grove の 5V を使う構成

センサ `VDD` を 5V にしたい場合:
- `VDD` は Grove の `5V` でもよい
- ただし `VIN(IO)` は必ず `3.3V`
- `GPIO1`, `SCL`, `SDA` も `3.3V` ロジックで扱う

つまり:
- `VDD = 5V`
- `VIN(IO) = 3.3V`
- `GPIO1 = 3.3V`
- `SCL/SDA = 3.3V GPIO`

この構成は配線が増えるので、まずは `Hat2.0 Bus + 3.3V 統一` のほうが楽。

## I2C 接続時の基本情報

### アドレス

デフォルト:
- 8bit 表記: `0x80` write / `0x81` read
- 7bit 表記: `0x40`

Arduino `Wire` では通常 `0x40` を使う。

アドレスは変更可能。
アプリケーションノートには `16` 個のアドレス候補が記載されている。

### 通信条件

- Fast mode 対応
- `400 kbit/s` まで
- burst read 可能
- repeated start 対応

### 主要レジスタ

距離取得に最低限必要なもの:

| アドレス | 内容 |
| --- | --- |
| `0x5E` | Distance[11:4] |
| `0x5F` | Distance[3:0] + Status[3:0] |
| `0x3F` | Command register |
| `0xA8` | Shift bit / integration count |
| `0xEE` | Software reset |

### 距離データの読み方

`0x5E` と `0x5F` の 2 byte を読む。

距離値:
- `distance = (byte0 << 4) | (byte1 >> 4)`

ステータス:
- `status = byte1 & 0x0F`

### Command register (`0x3F`)

主な bit:
- bit7: `MENA` median filter enable
- bit6: `XSHUT` software standby
- bit5..4: median filter sample count
- bit3..0: software command

主なコマンド:
- `0x00`: NOP
- `0x04`: single measurement
- `0x08`: shift reset
- `0x0C`: burst measurement

例:
- `0x30`: median 1 sample, standby off, command 0
- `0x34`: median 1 sample, single measurement
- `0x38`: median 1 sample, burst measurement
- `0x70`: standby on

### 高速化に効く設定

アプリケーションノートより:
- 積算回数 `N` は `0xA8` で変更可能
- `N=10` が初期値
- `N=1` にするとサンプリング周期を大きく短縮できる

実用上の開始点:
- `0xA8 = 0x00` で `N=1`
- `0x3F = 0x38` で burst measurement

アプリケーションノートの記載では:
- `N=10` では約 `19 ms`
- `N=1` では約 `1.9 ms`

つまり最速側は理論上 `500 Hz` 前後が目安。

### 精度優先に効く設定

精度優先なら:
- 積算回数 `N` を増やす
- median filter を有効のまま使う
- burst 連続読みより、必要に応じて single measurement にして評価する

高精度と高速度はトレードオフ。

## アナログ接続時の基本情報

`Vout(A)` は距離に応じたアナログ電圧。

代表値の目安:
- 約 `2.1V から 2.3V`: 4 cm
- 約 `1.9V から 2.1V`: 10 cm
- 約 `0.3V から 0.8V`: 50 cm

使い方:
- ESP32-S3 の `ADC1` ピンへ入れる
- `analogReadMilliVolts()` か ADC キャリブレーションを使う
- 単純な `analogRead()` の生値だけで終わらせず、実測で補正テーブルを持つ

注意:
- datasheet / application note では I2C 出力のほうが `Vout(A)` より早く安定するとされている
- 高サンプリングレート重視なら I2C が有利
- アナログはノイズ、ADC 非線形、電源ノイズ、配線長の影響を受けやすい

## このプロジェクトでの方針

まず試す構成:
1. センサは `3.3V` 動作
2. `GPIO1` は High 固定
3. `I2C` は `G43/G44`
4. `Vout(A)` は `G8` へ入力
5. I2C はまず `0x40` を使う
6. 高速評価は `N=1`
7. 精度評価は `N=10` と `N=1` を比較

### 確定配線表

このプロジェクトでまず組む配線:

| センサ線色 | 信号 | M5StickS3 Hat2.0 Bus |
| --- | --- | --- |
| 赤 | VDD | `3V3_L2` |
| 白 | Vout(A) | `G8` |
| 黒 | GND | `GND` |
| 橙 | VIN(IO) | `3V3_L2` |
| 紫 | GPIO1 | `3V3_L2` |
| 緑 | SCL | `G44` |
| 黄 | SDA | `G43` |

この配線なら:
- 電源はすべて 3.3V 系
- I2C は `G43/G44`
- アナログは `G8`
- Grove 端子は使わない

## テストファームの出力項目

`src/main.cpp` のテストファームは、シリアルに定期的に状態を出す。

表示例:

```text
mode=fast i2c=detected dist=544 status=4 raw=0x22_44 valid=yes analogRaw=2282 analogMv=1959 loopHz=9000.0 i2cHz=500.0 adcHz=500.0 loopUs=35
batch mode=fast count=10 intervalMs=2 samples=1020:544:4:1959:Y|1022:560:4:1961:Y|...
```

各項目の意味:

| 項目 | 意味 |
| --- | --- |
| `mode` | センサ設定モード。`fast` は `N=1`、`accurate` は `N=10` |
| `i2c` | I2C アドレス `0x40` に応答があるか。`detected` は ACK が返っている状態 |
| `dist` | `0x5E`, `0x5F` から組み立てた 12bit 距離データ |
| `status` | `0x5F` 下位 4bit のステータス |
| `raw` | 距離レジスタの生データ。`raw=0xMSB_LSB` 形式 |
| `valid` | 生データが `0xFF 0xFF` ではないかの簡易判定 |
| `analogRaw` | ESP32-S3 ADC の生カウント値 |
| `analogMv` | `analogReadMilliVolts()` による推定電圧[mV] |
| `loopHz` | メインループの実行周波数 |
| `i2cHz` | I2C 読み取り回数の実効周波数 |
| `adcHz` | アナログ読み取り回数の実効周波数 |
| `loopUs` | 直近ループ 1 回の処理時間[us] |

### `mode`

- `fast`
  - `0xA8 = 0x00`
  - 積算回数 `N=1`
  - 速度優先
- `accurate`
  - `0xA8 = 0x09`
  - 積算回数 `N=10`
  - 精度優先

### `dist`

距離レジスタ:
- `0x5E` = Distance[11:4]
- `0x5F` 上位 4bit = Distance[3:0]

組み立て式:

```cpp
distance = (byte0 << 4) | (byte1 >> 4);
```

注意:
- この値の単位は、実機ログを見ながら最終確認する
- まずは「I2C 側の距離データの変化量」として扱う

### `status`

`status = byte1 & 0x0F`

これは距離データの状態を表すビット群。
現時点ではビット単位の意味をまだコードに展開していないため、生の 0 から 15 の値として表示している。

見るポイント:
- 値が安定しているか
- 測距距離やモード変更で変化するか
- `0xFF 0xFF` のような無効データ時に偏るか

### `raw`

I2C から読んだ 2 byte をそのまま表示したもの。

例:
- `raw=0x22_44`
- `raw=0xFF_FF`

使い道:
- `dist` の計算元確認
- `status` の切り分け
- `0xFF 0xFF` のような無効読みに気づくため

### `valid`

簡易判定:
- `yes`: `raw != 0xFF 0xFF`
- `no`: `raw == 0xFF 0xFF`

これは「完全に正しい距離」という意味ではなく、
少なくとも `0xFF 0xFF` の明らかな無効値ではない、という程度の判定。

### `analogRaw`

ESP32-S3 の ADC が返した生のカウント値。

使い道:
- ノイズ量の観察
- mV 換算前の元値確認
- サンプリング時のブレ比較

### `analogMv`

`analogReadMilliVolts()` による推定電圧[mV]。

使い道:
- アナログ出力の変化を直感的に見る
- I2C の `dist` と比較する

目安:
- 2V 前後なら近距離側
- 数十 mV しか出ないなら配線ミスや未接続を疑う

### `loopHz`, `i2cHz`, `adcHz`

処理速度の観測用。

- `loopHz`
  - `loop()` 全体の回転数
- `i2cHz`
  - I2C 距離読み出しの実効周波数
- `adcHz`
  - アナログ読み取りの実効周波数

見るポイント:
- `loopHz` は MCU の空回り速度なので、センサ更新速度そのものではない
- `i2cHz` と `adcHz` が、実際にセンサ仕様へ合わせて制限された読み取り頻度
- `fast` ではおおむね `500Hz` 付近、`accurate` では `50Hz` 付近が目安
- ログ出力や描画追加で低下しすぎていないか

### バッチ出力

センサ値は 1 サンプルごとに長い行を出さず、`10` サンプルをまとめて 1 行でシリアル出力する。

形式:

```text
batch mode=fast count=10 intervalMs=2 samples=1020:544:4:1959:Y|1022:560:4:1961:Y|...
```

各サンプルの並び:

```text
timestampMs:distance:status:analogMv:valid
```

意味:
- `timestampMs`: 取得時刻[ms]
- `distance`: I2C 距離値
- `status`: I2C ステータス
- `analogMv`: アナログ電圧[mV]
- `valid`: `Y` は `raw != 0xFF 0xFF`, `N` は `raw == 0xFF 0xFF`

この方式で、全サンプルを取りこぼさずにリアルタイム確認しやすくしている。

### ディスプレイ表示

M5StickS3 内蔵ディスプレイには履歴グラフを表示する。

- 上段: I2C 距離値
- 下段: アナログ電圧[mV]
- 1 点が 1 サンプル
- `10` サンプルたまるごとにまとめて再描画

つまり:
- 各サンプルごとに画面更新しない
- まとめ描画にして表示負荷を抑える
- 履歴は直近 `120` サンプルを保持する

### `loopUs`

最後のループ 1 回にかかった時間[us]。

使い道:
- 処理負荷の増減確認
- ログ出力や I2C 設定変更で重くなっていないかの確認

## テストファームのシリアルコマンド

| コマンド | 意味 |
| --- | --- |
| `h` または `?` | ヘルプ表示 |
| `f` | 高速モード `N=1` + burst |
| `a` | 精度優先モード `N=10` + burst |
| `s` | single measurement コマンド送信 |
| `b` | burst measurement コマンド送信 |
| `p` | I2C 再 probe |
| `r` | 現在値を 1 回だけ CSV で表示 |
| `l` | 10 サンプル単位のバッチシリアル出力 on/off |
| `d` | ディスプレイグラフ表示 on/off |

観測項目:
- I2C の更新周期
- I2C のジッタ
- アナログの ADC ノイズ
- 距離固定時の分散
- サンプルレートを上げたときの実効精度

## 実装前の注意

- Grove の `5V` を使う場合は M5StickS3 側で外部 5V 出力の有効化条件を確認する
- `VIN(IO)` に `5V` を入れない
- `GPIO1` を Low にすると standby に入る
- I2C を使うなら `GPIO1` は High 前提で設計する
- I2C とアナログを同時評価するなら、`Vout(A)` 用に I2C とは別ピンを確保する
- 配線を長くしすぎない
- ADC 評価では GND を確実に共通化する
