<div align="center">
  <img src="../icon.jpg" width="100" alt="HomeNX2">
  <h1>HomeNX2</h1>
  <p><strong>Nintendo Switch 2 向けネイティブ Home Assistant クライアント</strong></p>
  <p>0.5.1 alpha · C++20 & SDL2 · English / Español / 日本語 · WebKit 不要</p>
  <p><a href="../README.md">English</a> · <a href="README.es.md">Español</a> · <a href="#switch-2-向けビルド">ビルド</a> · <a href="#接続方法">接続方法</a> · <a href="#操作方法">操作方法</a></p>
</div>

HomeNX2 は Home Assistant の REST API に直接接続するネイティブクライアントです。ブラウザや Lovelace ダッシュボードは不要で、コントローラーまたはタッチスクリーンで自宅のスマートデバイスを閲覧・操作できます。

> **Alpha:** ソースコードのみ提供。スクリーンショットは架空デバイスを用いたデスクトップ SDL2 レンダリング結果です。Switch 2 実機、実際の統合環境、hbmenu への復帰は実機検証が必要です。

## 主な機能

- **シンプルな4タブ構成:** ホーム、部屋、お気に入り、設定の4つのメインタブ。`−` ボタンで検索を開けます。
- **日本語 / 英語 / スペイン語対応:** ホーム画面の `X` ボタン、または設定タブの「言語」からいつでも切り替え可能。IPA Pゴシックフォントを同梱し、UI および日本語のデバイス名・部屋名を表示できます。
- **インタラクティブなホーム概要・通知受信箱:** アラート、在宅状況、照明を一覧・操作可能。アラート画面から `X` で Home Assistant の永続通知を確認できます。
- **統合された空調コントロール:** 目標温度スライダーと HVAC・風量・プリセット・風向モードを1パネルで操作できます。
- **カメラ・エネルギー履歴・シーン:** カメラの手動/自動スナップショット更新（3秒間隔）、エネルギーセンサーの 1/6/24 時間履歴グラフ、シーン実行に対応しています。

## Switch 2 向けビルド

Linux または WSL2 上で Docker と libounce / `switch2_rules` を含む [ounce-devkit](https://github.com/ouncebrew/ounce-devkit) イメージを使用します。

```bash
bash switch2.sh
```

生成された `dist/switch/HomeNX2/HomeNX2.nro` を `sdmc:/switch/HomeNX2/HomeNX2.nro` にコピーしてください。

## 接続方法

Home Assistant のベース URL（Lovelace や `/api` の末尾なし）と、プロフィールから発行した長期アクセストークンを使用します。

- QRコード、手動入力、または `servidor.json`（[サンプル](../servidor.ejemplo.json) を参照）で設定できます。
- QRコード設定時は同じ信頼できる Wi-Fi ネットワークを使用し、トークン入力前に本体画面に表示される証明書の SHA-256 フィンガープリントをブラウザ側で確認してください。
- 接続に成功すると設定が保存され、次回起動時から「マイホームを開く」が表示されます。
- トークンは平文で保存されるため、設定ファイルやスクリーンショット・QRコードを共有しないでください。

## 操作方法

| 入力 | 動作 |
| --- | --- |
| 十字キー / タッチ | 項目・部屋の移動 |
| A / B | 決定・適用 / 戻る |
| L / R | タブ切り替え |
| ZL / ZR | ページ送り / お気に入りの並び替え / ホーム指標のリセット・割り当て |
| Y | 外観・室内ビュー切替 / お気に入り登録 |
| X / − | クイック オン/オフ（対応デバイス）または更新 / `−` で検索 |
| + | 終了 |

## デスクトップ開発・テスト

ビルド・テスト手順は [development.md](development.md) を参照してください。

```bash
bash desktop.sh
SDL_VIDEODRIVER=dummy ./HomeNX2-linux --ui-050-ja
HOMENX2_TEST_LANGUAGE=ja python3 tests/ui_service.py
```

## クレジット

Created by [Alberto Antonio Mariscal Casado](https://github.com/amariscalc).
日本語フォントとして IPA Pゴシック（IPA Font License v1.0、詳細は `vendor/IPA-FONT-LICENSE`）を同梱しています。
