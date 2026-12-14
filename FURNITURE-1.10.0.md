# 參考客廳家具套件 1.10.0

新增 F02 淺橡木茶几、F03 暖白懸浮電視櫃模組、F04 壁掛電視、D03 高植栽，以及 D01 三色抱枕。
完整 lounge 目錄由 31 增至 38 個模型，Unreal 全部目錄由 174 增至 181 個模型。
這次更新家具套件版本，不變更遊戲主程式版本。

| Asset ID（均加上 homeform-lounge/ 前綴） | 寬 × 深 × 高（cm） |
| --- | --- |
| reference-coffee-table-oak-110 | 110 × 55 × 38 |
| reference-floating-cabinet-white-80 | 80 × 38 × 30 |
| reference-wall-tv-65 | 145 × 5 × 84 |
| reference-indoor-tree-150 | 60 × 60 × 150 |
| reference-cushion-forest-45 | 45 × 15 × 45 |
| reference-cushion-olive-45 | 45 × 15 × 45 |
| reference-cushion-ivory-45 | 45 × 15 × 45 |

來源 GLB、來源設定與 SHA-256 在 `SourceAssets/model-packs/lounge`；Unreal 網格和材質已匯入
`Content/Homeform/Models/homeform_lounge_reference_*`。執行時目錄在 `Content/Homeform/Data/catalog.json`。
尺寸為使用者確認的規畫值；造型為參考照片的近似，不是照片量測或原廠模型。

## 檢視

在 Unreal 開啟 `/Game/Homeform/Maps/ReferenceLivingPreview`，可檢視七個新模型、三節拼接櫃及材質。
這是獨立檢視場景，沒有改動 B09 房間，也不表示正式家具編輯介面已完成。
電視是關機靜態模型；櫃門固定、不含燈帶；抱枕為固定布形；植栽與盆器為單一物件。
櫃體建議底部離地 20 cm，電視底部離地 80 cm；高度需手動設定。

## 重建新模型

從 repository 根目錄執行（只需 Node.js，無外部模組）：

```powershell
node Scripts/AssetBuilders/build_reference_living.mjs --pack SourceAssets/model-packs/lounge
node Scripts/AssetBuilders/build_reference_living.mjs --pack SourceAssets/model-packs/lounge --check
```

調整造型或尺寸時修改 builder；它會更新七個 GLB、來源設定及 `reference-living-entries.json`。
接著將該 entries 清單更新到 lounge catalog，再執行 `Scripts/import_catalog.py` 更新 Unreal 資產及執行時目錄。
材質編譯需要渲染器，匯入時使用 `-RenderOffscreen`，不要使用 `-NullRHI`。
`Scripts/preview_reference_living.py` 可重建檢視場景並在 `Saved/Screenshots` 輸出圖片；只重建該專用場景。

## 驗證

- 完整套件可重建並逐位元組比對。
- ZIP 內 38 個模型的 SHA-256 均符合 catalog。
- 181 個來源模型的 Unreal 座標轉換、底部基準與尺寸驗證通過。
- Unreal 實際匯入成功；檢視場景驗證七個新網格、材質插槽、尺寸及碰撞資料。
- 本次未重新打包遊戲執行檔。
