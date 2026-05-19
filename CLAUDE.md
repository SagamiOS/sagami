# SagamiOS — CLAUDE.md

SagamiOSは x86_64 向けの自作OSです。
GRUB2 (Multiboot2) でブートし、独自のグラフィカルデスクトップ環境を持ちます。

## ビルドと実行

```sh
# ビルドのみ
wsl make

# ISO作成 + QEMU起動（通常の開発フロー）
wsl make run-qemu

# 別のユーザランドプログラムを init として起動
wsl make run-qemu USER_PROGRAM=mines

# クリーン
wsl make clean
```

**ツールチェーン（WSL環境で実行）**
- カーネル: `g++ -m64 -mcmodel=large -mno-red-zone -O3 -std=c++20 -ffreestanding -fno-exceptions -fno-rtti`
- アセンブラ: `gcc` (GNU AS)
- リンカ: `ld -m elf_x86_64`
- ユーザランドアプリ: `gcc -m64 -mcmodel=large -mno-red-zone -O3 -std=c11 -ffreestanding`
- ブートイメージ: `grub-mkrescue`
- エミュレータ: `qemu-system-x86_64`

## ディレクトリ構成

```
SagamiOS/
├── kernel/
│   ├── arch/x86/          # アーキテクチャ依存コード
│   │   ├── boot.S         # Multiboot2ヘッダ + ロングモード移行
│   │   ├── gdt_load.S     # GDT/TSS ロード (lgdt, ltr)
│   │   ├── interrupts.S   # 割り込みハンドラスタブ
│   │   ├── user_mode.S    # Ring 3 へのジャンプ
│   │   └── user_test.S    # ユーザモードスモークテスト
│   ├── include/sagami/kernel/   # カーネルヘッダ
│   ├── generated/         # 自動生成コード (フォント・カーソル・壁紙)
│   ├── src/               # カーネルソース
│   └── linker.ld          # リンカスクリプト（カーネルは 1MiB 以降に配置）
├── userland/
│   ├── lib/
│   │   ├── sagami_syscalls.h    # ユーザランドシステムコールインターフェース
│   │   ├── sagami_graphics.h   # グラフィックスAPI
│   │   └── start.S             # ユーザランドエントリポイント
│   ├── init/              # 最小init
│   ├── terminal/          # デフォルトinitプログラム（端末エミュレータ）
│   ├── swm/               # ウィンドウマネージャ
│   └── probe/             # デバッグ/探索ツール
├── apps/                  # シンプルな単一ファイルアプリ (terminal.c, mines.c 等)
├── tools/                 # ホスト側ツール (fontgen, cursorgen, wallpapergen)
├── fonts/                 # フォントファイル (DejaVuSansMono.ttf)
├── cursors/               # カーソル画像 (.cur)
├── wallpaper/             # 壁紙 (.bmp)
└── grub/grub.cfg          # GRUBの設定
```

## アーキテクチャ概要

### ブートシーケンス

1. **GRUB** が `boot.S` の `_start` (32ビットプロテクトモード) を呼び出す
2. `boot.S` で 4段階ページテーブル構築 (0〜4GiBのアイデンティティマッピング)、SSE有効化後、ロングモード移行
3. `kernel_main(multiboot_magic, multiboot_info)` を呼び出す
4. `initializeGdt()` → `initializeVideoDriver()` → `initializeHardwareDevices()` 等の順に初期化
5. フレームバッファを取得し `Desktop` を描画
6. `initializePaging()` (ユーザプロセス用) → `runEmbeddedInitProcess()` でinitをロード
7. `initializePit()` / `initializePs2Input()` 後に `sti` で割り込みを有効化し、メインループへ

### ウィンドウマネージャとUIの特徴

- モダンなウィンドウ装飾: 丸みを帯びたコーナー、ドロップシャドウ、グラデーション効果
- 伝統的なウィンドウコントロール: 右上に `- □ ×` (最小化、最大化/復元、閉じる) ボタン
- 改良されたタスクバッタ: アプリケーションアイコン、ウィンドウタイトル、システムトレイエリア、ホバー効果
- テーマサポート: ライトとダークテーマの切り替え
- スムーズなウィンドウ移動: 画面境界でのクリッピングによりウィンドウが画面外にドラッグされない
- キーボード入力: 完全に機能するコンソール入力とPS/2キーボードサポート

### カーネル空間のメモリマップ

| 領域 | 説明 |
|---|---|
| `0x000000 - 0x100000` | 下位1MiB (BIOS/ハードウェア領域) |
| `0x100000 -` | カーネルテキスト/データ (リンカで `1M` ベース) |
| `0x40000000 -` | ユーザプロセスコード領域 |
| `0xBFFFE000` 前後 | ユーザスタック |

ページング (`Paging.cpp`):
- 起動時の簡易マッピングは `boot.S` (2MiB大ページで0〜4GiB)
- ユーザプロセス起動時に `initializePaging()` でカーネル独自の PML4 をインストール (64GBまで対応)
- フレームバッファ領域は `PageWriteThrough` を設定

### システムコール規約

`int $0x80` によるソフトウェア割り込みを使用します。

| レジスタ | 役割 |
|---|---|
| `rax` | システムコール番号 |
| `rbx` | 引数0 |
| `rcx` | 引数1 |
| `rdx` | 引数2 |
| `rax` (返り値) | 戻り値 (負値はエラー) |

主なシステムコール番号:

| 番号 | 名前 | 説明 |
|---|---|---|
| 2 | `write` | fd へ書き込み |
| 3 | `mmap` | メモリマップ (共有メモリオブジェクト) |
| 4 | `poll` | fd のデータ有無を確認 |
| 6 | `open` | ファイルを開く |
| 7 | `close` | fd を閉じる |
| 8 | `memfd_create` | 無名メモリオブジェクト作成 |
| 9 | `read` | fd から読み込み |
| 14 | `system_info` | システム情報取得 |
| 15 | `reboot` | 再起動 |
| 16 | `shutdown` | ACPI電源オフ |
| 18 | `sleep` | ミリ秒スリープ |
| 22 | `readdir` | ディレクトリエントリ読み込み |

### GDT セグメントセレクタ

| セレクタ | 説明 |
|---|---|
| `0x00` | null |
| `0x08` | 64bitカーネルコード (DPL=0, L=1) |
| `0x10` | 64bitカーネルデータ (DPL=0) |
| `0x18` | 64bitユーザコード (DPL=3, L=1) |
| `0x20` | 64bitユーザデータ (DPL=3) |
| `0x28` | TSS (64bit, システムセグメント) |

### 主要ハードウェアドライバ

| モジュール | ハードウェア |
|---|---|
| `Bga.cpp` | Bochs Graphics Adapter (BGA/VBE) |
| `VboxGuest.cpp` | VirtualBox Guest Extensions (解像度変更) |
| `VideoDriver.cpp` | BGA + VBox 統合ビデオドライバ |
| `Network.cpp` | Intel e1000 NIC |
| `Ata.cpp` | IDE/ATA ストレージ |
| `Fat32.cpp` | FAT32 ファイルシステム |
| `Ps2Keyboard.cpp` | PS/2 キーボード |
| `Ps2Mouse.cpp` | PS/2 マウス |
| `Audio.cpp` | Intel HDA オーディオ |
| `Pic.cpp` | 8259A PIC (IRQ管理) |
| `Pit.cpp` | 8253/8254 タイマ |

### VFS (仮想ファイルシステム)

デバイスファイル形式で特殊ファイルを提供:

| パス | 説明 |
|---|---|
| `/dev/fb0` | フレームバッファ (mmap可能) |
| `/dev/input` | 入力イベントキュー (キーボード/マウス) |
| `/dev/net` | ネットワークソケット |
| `/dev/audio` | オーディオ出力 |
| `/dev/rtc` | リアルタイムクロック |
| `/` (ATA+FAT32) | ディスクファイルシステム (検出時) |

## コーディング規約

### カーネルコード (C++20)

- **名前空間**: `sagami::kernel` 以下に定義
- **クラス名**: PascalCase (`Desktop`, `Framebuffer`)
- **関数名**: camelCase (`initializeGdt`, `serialWrite`)
- **定数**: `constexpr` + `kUpperCamelCase` (`kTimerHz`, `kBackBufferWidth`)
- **グローバル変数**: `g_` プレフィックス (`g_desktop`, `g_back_buffer`)
- **例外・RTTI・STL**: 使用禁止 (`-fno-exceptions -fno-rtti -nostdlib`)
- **`new`/`delete`**: 原則禁止。静的バッファかページアロケータを使用
- **デバッグ出力**: `serialWrite()` を使用 (シリアルポート COM1 = `stdio`)

### アセンブリコード

- AT&T構文 (GAS)
- `code32` / `code64` で明示的にモードを切り替える
- スタックは16バイトアライン (`call` 前)
- セクションの末尾に `.section .note.GNU-stack,"",@progbits` を必ず記載 (NXスタック警告防止)

### ユーザランドコード (C11)

- `userland/lib/sagami_syscalls.h` のみをインポート
- グラフィックスは `sagami_graphics.h` を使用
- 標準ライブラリ (`libc`) は使用不可 (`-nostdlib`)
- エントリポイントは `void sagami_main(void)` (via `start.S`)

## 重要な制約事項と既知の注意点

### SSE / 浮動小数点
- `-O3` でコンパイラがSSE命令を生成する場合がある
- `boot.S` にて CR4.OSFXSR / CR4.OSXMMEXCPT を有効化済み
- カーネル内での浮動小数点演算は避けること

### ページテーブルの注意
- `boot.S` の起動時マッピングは 0〜4GiB のアイデンティティマップ (2MiBページ)
- `initializePaging()` は**ユーザプロセス起動時にのみ**呼び出す (カーネル初期化より後)
- フレームバッファの物理アドレスは `setFramebufferIdentityMapping()` で登録が必要

### マルチブートパラメータ
- `boot.S` は `multiboot_magic` / `multiboot_info` を一時的にメモリに保存してから `kernel_main` へ渡す (ロングモード移行で EAX/EBX が壊れるため)

### VirtualBox 固有
- 解像度変更は `VboxGuest` + BGA の両方を使用
- フレームバッファのピッチ (1行のバイト数) はVirtualBoxがハードウェア側で丸める場合があり、BGA の `VBE_DISPI_INDEX_VIRT_WIDTH` から実際のピッチを取得すること

### シリアルデバッグ
- QEMU起動オプション `-serial stdio` によりシリアルがターミナルに出力される
- カーネルのすべての主要な初期化ステップで `serialWrite()` でログを出力する習慣にする

## デバッグの手順

1. `wsl make run-qemu` でシリアル出力を確認
2. クラッシュ箇所の手前の関数に `serialWrite("checkpoint\n")` を追加して二分探索
3. アドレスの確認が必要な場合はシリアルへの hex 出力ヘルパーを一時的に追加
4. QEMU の `-d int,cpu_reset` オプションで例外情報を確認できる:
   ```sh
   qemu-system-x86_64 -cdrom build/sagami-os.iso -m 1G -serial stdio -d int,cpu_reset -D /tmp/qemu.log
   ```
