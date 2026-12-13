# Homeform B09F14 — Unreal / Lumen 原型

此為獨立的 Unreal 居家設計遊戲 repository，目前是移植中的基礎版本。已帶入 174 個原模型與 PBR 材質，並加入專案資料、結構鎖定、復原及動態家具元件；正式佈置介面與使用者觸發的座位互動尚未完成。進度與已知限制請見 [MIGRATION.md](MIGRATION.md) 與 [DEVELOPMENT.md](DEVELOPMENT.md)。

獨立於 Godot 的 Unreal Engine 5.9 專案。沿用`SourceAssets/Projects/B9.homeform.json`（B09F14 CAD 轉換）的牆線、四支柱、門窗、地板與 330 cm 樓高。保留暖灰白牆、米灰地板的配色；沒有移植家具編輯器。

## 啟動

需要 Unreal Engine 5.9、Visual Studio 2022 的 C++ 編譯工具與 Windows SDK 10.0.22621 或更新版本。

雙擊 `Play-B09.cmd`，或在此目錄執行：

```powershell
.\Start-B09.ps1
```

腳本先編譯，首次自動生成地圖，然後開啟可玩的視窗。預設引擎路徑為 `F:\Epic\UE_5.9`。其他位置可用 `-EngineRoot` 指定。`-EditorOnly` 開啟編輯器；`-BuildScene` 依 JSON 重新生成地圖（會取代生成地圖內的手動修改，請先備份）；`-Package` 打包至 `Saved\Packaged`。

也可以開啟 `HomeformB09.uproject`，在 `/Game/B09/Maps/B09F14` 按 Play。`SceneBuilder.uproject` 僅供不含 C++ 的編輯器場景生成，遊戲請開啟主專案。

## 操作

| 按鍵 | 功能 |
| --- | --- |
| WASD / 滑鼠 | 漫遊 / 視角 |
| L | 燈槽開關 |
| + / - | 燈槽亮度 0–200% |
| T | 切換 3000 / 4000 / 6500 K |
| O | 直接照明比較燈 |
| N | 日光 / 夜間 |
| G | 全域間接光 GI 開關比較 |
| R | 回到客廳起點 |
| Esc | 編輯器停止 Play；獨立視窗用 Alt+F4 關閉 |

初始為夜間、僅燈槽、3000 K。看天花板與牆面後按 G，比較 Lumen 的反彈光；再按 L 關閉燈槽，讓 GI 累積數秒後應接近全黑。日光模式採用較低的獨立固定曝光，避免夜間曝光導致過曝；不同模式的畫面亮度不代表實際照度比例。

## 照明做法

客餐廳設四段上照燈槽，遮光底板與側唇為實體幾何，Rect Light 朝上照天花板，使用 Lumen 軟體光線追蹤計算反彈，沒有用隱藏點光源填亮房間。Rect Light 的亮度採流明；數值僅供視覺原型，未做照度校正。

建築以獨立靜態網格方塊生成，使用專案內的距離場網格，適用 Lumen 軟體追蹤。無需 RTX，但需要支援 DX12/SM6 的顯卡。所有建築尺寸從公尺轉成公分，座標採 `Unreal(X,Y,Z)=Godot(X,Z,Y)*100`，旋轉方向同步轉換。

門保持開口；窗戶只有窗框，尚未加玻璃與開門動畫。天花板依室內地板區塊生成。燈槽為本原型新增設計，並非原始 CAD 的既定裝潢。牆地材質是原配色的 PBR 材質，沒有宣稱重現所有原材質紋理。尚未移植 Godot 的自訂材質 shader、家具擺放、存檔及模型套件。

## 驗證與重建

```powershell
& 'F:\Epic\UE_5.9\Engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe' Scripts\check_geometry.py
```

場景生成日誌在 `Saved\Logs`，成功標記為 `B09_SCENE_BUILD_OK`，幾何摘要在 `Saved\scene-manifest.json`。

本機已完成 Development Editor C++ 編譯與實際遊戲啟動，使用 Unreal 5.9、Visual Studio 14.44.35230、Windows SDK 10.0.26100、RX 480 8GB。建築檢查驗證 152 個區塊的 Unreal 實際位置與包圍盒、所有門窗開口，以及四個燈槽光源朝向。自動遊戲檢查另有地板碰撞斷言，並輸出燈槽暖光、GI 關閉、全關燈、日光、冷白光的截圖。

遊戲自動檢查可用以下指令重跑，約 90 秒後自動關閉：

```powershell
& 'F:\Epic\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' "$PWD\HomeformB09.uproject" /Game/B09/Maps/B09F14 -game -RenderOffscreen -B09Smoke -windowed -ResX=1280 -ResY=800 -unattended
```

日誌完成標記為 `B09_SMOKE_COMPLETE`，截圖在 `Saved\Screenshots`。這些是功能與畫面檢查，並非照度校正或正式效能基準測試。
