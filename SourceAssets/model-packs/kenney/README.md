# Kenney 通用家具套件 1.0.0

來源：Kenney Furniture Kit 2.0，https://kenney.nl/assets/furniture-kit 。
原始模型採 CC0 授權，隨附 LICENSE.txt。

在 Homeform 選「匯入 → 安裝物件套件 ZIP…」，選擇 Homeform-Kenney-1.0.0.zip。
模型依家具屬性出現在椅子、沙發、床、桌子、架子、收納櫃、地毯、其他配件與燈光等分類。

保留原始低多邊形外觀和內嵌材質；將原始比例統一放大兩倍（一般餐椅總高約 94 cm），
原點置於底部中心，使用公尺、Y 向上。這是通用比例，並非實際品牌產品測量尺寸。
椅子、長凳、腳凳、沙發與床附可坐屬性；座高根據模型水平表面估算。
可在右側家具屬性調整座高、座位範圍和前後位置。燈具附通用光源設定，並非照明實測。
裝飾用門、牆、樓梯等仍是靜態模型，沒有原生建築開口或樓梯導航行為。

重建：`node tools/build_kenney_pack.mjs`；核對：`node tools/build_kenney_pack.mjs --check`。
需保留專案根目錄下載的 `kenney_furniture-kit` 原始資料夾。
