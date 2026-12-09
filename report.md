# Final Project Report: Store Inventory and Multi-Batch Pricing System

## 0. Basic Information

| Item | Content |
| --- | --- |
| Name | <your name> |
| Student ID | <student ID> |
| GitHub repo URL | <https://github.com/Ryan-Sung/icp-final-project> |
| Development environment | Ubuntu 26.04.1 LTS, Claude Code（終端機）, gcc 15.2.0, GNU make |
| Did you use AI? | Yes |

## 1. Program Structure

| File | Job | Main functions / contents |
| --- | --- | --- |
| `main.c` | 從標準輸入逐行讀指令、解析參數，呼叫對應模組的函式；QUIT 時釋放所有記憶體並回傳 0 | `main()` |
| `store.h` | 商品、批次、促銷、整體資料（`Store`）的 struct 定義，以及 `store.c` 的函式宣告與共用常數 | `Batch`, `Product`, `Promo`, `Store`, `ID_LEN`, `NAME_LEN`, `NO_PRICE` |
| `store.c` | 商品 linked list（依 ID 排序）與每個商品的 FIFO 批次佇列；IMPORT、PRICE、PROMO、QUERY、REPORT | `store_add_product()`, `store_find()`, `product_append_batch()`, `product_take()`, `store_free()`, `cmd_import()`, `cmd_price()`, `cmd_promo()`, `cmd_query()`, `cmd_report()` |
| `cart.h` | 購物車與購物車品項的 struct 定義、`cart.c` 的函式宣告 | `CartItem`, `Cart`, `CartList` |
| `cart.c` | 開啟中購物車的 linked list；CART、ADD、CHECKOUT（檢查、計價、FIFO 扣庫存、贈品、累計） | `cmd_cart()`, `cmd_add()`, `cmd_checkout()`, `run_checkout()`, `choose_gift()`, `carts_free()` |
| `fileio.h` | `fileio.c` 的函式宣告 | `cmd_save()`, `cmd_load()` |
| `fileio.c` | 依附錄 A 格式 SAVE / LOAD | `cmd_save()`, `cmd_load()`, `parse_save()` |

一個指令的處理流程：`main()` 用 `fgets` 讀一行、`strip_newline()` 去掉換行（也處理 Windows 的 `\r\n`），先用 `sscanf` 取出指令名稱，再依指令用 `sscanf` 取出參數，呼叫對應的 `cmd_xxx()`。每個 `cmd_xxx()` 自己負責檢查錯誤、修改資料、印出結果，所以 `main.c` 只做分派。

## 2. Data Structures

```c
/* store.h */
/* One stock batch. Batches of a product form a FIFO queue. */
typedef struct Batch {
    int id;              /* global batch ID */
    int qty;             /* quantity still left in this batch (> 0) */
    int cost;            /* unit cost */
    struct Batch *next;  /* next (newer) batch */
} Batch;

/* One product. Products form a linked list sorted by ID (ASCII order). */
typedef struct Product {
    char id[ID_LEN];
    char name[NAME_LEN];   /* kept exactly as given, spaces included */
    int price;             /* NO_PRICE if not set */
    Batch *head;           /* oldest batch: taken first */
    Batch *tail;           /* newest batch: new imports go here */
    struct Product *next;
} Product;

/* The current promotion: when a cart has at least n of A, B costs percent% */
typedef struct {
    int active;            /* 0 = no promotion */
    char a[ID_LEN];
    int n;
    char b[ID_LEN];
    int percent;
} Promo;

/* Everything that SAVE writes and LOAD replaces (carts are not part of it). */
typedef struct {
    Product *products;     /* sorted by ID */
    Promo promo;
    long long revenue;     /* accumulated TOTAL of all checkouts */
    long long cogs;        /* accumulated COST of goods sold */
    long long gift_cost;   /* accumulated cost of gifts */
    int next_batch;        /* ID the next imported batch will get */
} Store;

/* cart.h */
/* One product line of a cart. Items are kept sorted by product ID. */
typedef struct CartItem {
    char pid[ID_LEN];
    int qty;                 /* total quantity after all ADDs */
    struct CartItem *next;
} CartItem;

typedef struct Cart {
    char id[ID_LEN];
    CartItem *items;
    struct Cart *next;
} Cart;

/* All open carts. */
typedef struct {
    Cart *head;
} CartList;
```

```
Store.products --> [P001] -------------------> [P002] --> NULL    (sorted by ID)
                     | head           | tail     | head = tail
                     v                v          v
                   [#1 qty=2] --> [#2 qty=4]   [#3 qty=4]         (FIFO: head = oldest)

CartList.head --> [C2] --------------> [C1] --> NULL              (open carts only)
                   | items              | items
                   v                    v
                 [P001 x3] --> [P002 x1]   ...                    (sorted by pid)
```

- **FIFO 順序**：每個商品同時保留 `head` 與 `tail`。進貨用 `product_append_batch()` 接在 `tail` 後面，出貨用 `product_take()` 從 `head` 開始取，所以佇列順序就是進貨順序。
- **何時釋放**：`product_take()` 把某批次的 `qty` 扣到 0 時，立刻呼叫 `product_remove_head()` 移除並 `free`；移除最後一個批次時把 `tail` 設為 `NULL`（附錄 B 的寫法）。購物車在 CHECKOUT（不論成功失敗）時移除並釋放。QUIT 時 `main()` 呼叫 `carts_free()` 與 `store_free()`，先釋放每個商品的批次，再釋放商品本身。
- 商品串列與購物車品項都保持排序，所以 REPORT、SAVE、收據與結帳檢查都只需照串列順序走一遍。

## 3. Key Logic

### 3.1 IMPORT

`store.c: cmd_import()` 先完整讀完檔案，每行用 `parse_stock_line()` 拆解：以 `strstr` 依序找出 `###`、`@@@`、`&&&`，ID 是開頭到 `###`，名稱是 `###` 與 `@@@` 之間的原始字元（用 `memcpy`，所以前後空白都保留），數量與成本用 `sscanf("%d")` 讀。解析結果先放進暫存的 `Pending` 串列；讀檔過程若發生錯誤就丟棄暫存並輸出 `ERR FILE_OPEN`，資料完全不變。全部讀完後才依序套用：`store_add_product()` 找到或建立商品（新商品插入排序位置、無價格），再用 `s->next_batch++` 分配批次 ID 並接到該商品的 `tail`。同一商品、同成本的行也各自成為一個批次。

### 3.2 CHECKOUT

`cart.c: cmd_checkout()` 先把購物車從開啟清單移除（所以成功或失敗都會關閉），再呼叫 `run_checkout()`：

1. **檢查**：照品項（已依 ID 排序）逐一檢查「有價格」再檢查「`product_stock()` ≥ 數量」。這一步只讀不寫，遇到第一個錯誤就印出並 `return`，因此失敗時庫存與累計金額都不會變。
2. **計價**：若有促銷且購物車內 A 的數量 ≥ N，B 那一行用 P%，其餘 100%；`subtotal = (price*qty*P + 50) / 100`，用 `long long` 計算。
3. **FIFO 扣庫存**：每個品項呼叫 `product_take()`，從 `head` 開始扣，跨多個批次時一個一個用完、釋放，累加「扣掉數量 × 該批成本」得到 COST。
4. **贈品**：`total / 1000` 個。每送一個都重新呼叫 `choose_gift()`：掃描所有「有價格且 `head != NULL`」的商品，取 `price - head->cost` 最小者；因為串列依 ID 排序且只在「嚴格更小」時更新，同分會留下 ID 最小的。送出時記錄 `head->cost`、`product_take(g, 1)`。找不到商品就停止並印 `GIFT_SHORT`。
5. **累計**：把 TOTAL、COST、贈品成本加到 `Store` 的累計值，印出 PROFIT。

### 3.3 SAVE and LOAD

`fileio.c: cmd_save()` 依序寫出五個區段；商品與批次直接照排序串列與 FIFO 佇列的順序寫，所以自然符合「依 ID、同商品內依 FIFO」的要求。沒有價格寫 `-1`（`NO_PRICE` 就定義為 -1）。`NEXT_BATCH` 寫的是 `next_batch` 本身，不從剩餘批次推算。

`cmd_load()` 先把檔案解析進一個**新的區域變數 `Store loaded`**（`parse_save()`），名稱那一行用 `fgets` 整行讀入、只去掉換行字元，因此空白會保留。批次依檔案順序用 `product_append_batch()` 接到尾端，批次 ID 直接用檔案中的值，所以 ID 與 FIFO 順序都和存檔前相同。解析成功後才 `store_free()` 舊資料、把 `loaded` 換上，並 `carts_free()` 關閉所有購物車。

### 3.4 Error Handling

| 錯誤 | 偵測位置 |
| --- | --- |
| `NO_PRODUCT` | `cmd_price()`, `cmd_query()`（`store.c`）, `cmd_add()`（`cart.c`）中 `store_find()` 回傳 `NULL` |
| `NO_CART` | `cmd_add()`, `cmd_checkout()` 中 `cart_slot()` 找不到開啟中的購物車 |
| `NO_PRICE`, `INSUFFICIENT <pid>` | `run_checkout()` 第 1 步 |
| `FILE_OPEN` | `cmd_import()`, `cmd_load()` 的 `fopen(..., "r")`，`cmd_save()` 的 `fopen(..., "w")` 失敗 |

- ADD 同時遇到「購物車已關閉」與「商品不存在」時，印 `ERR NO_CART`：`cmd_add()` 先查購物車、找不到就 `return`，之後才查商品。
- LOAD 開不了檔時，`cmd_load()` 在 `fopen` 失敗就 `return`，還沒碰到現有資料或購物車；即使檔案開得了但解析失敗，也只會丟棄暫存的 `loaded`。
- 已關閉的購物車會從串列移除，所以之後同一個 ID 可以再被 CART 建立。

## 4. Testing

```text
Program: /home/gdd/Desktop/ICP/final-project/src/inventory
Tests:   /home/gdd/Desktop/ICP/final-project/src/tests

PASS P01
PASS P02
PASS P03
PASS P04
PASS P05
PASS P06
PASS P07
PASS P08
PASS P09
PASS P10

Result: 10 of 10 tests passed.
```

另外寫了 4 組自己的測試（`mytests/`，用 `mytests/run.sh` 執行，會比對標準輸出與存檔），預期輸出是依規格手算的：

| # | What it checks | Result |
| --- | --- | --- |
| T1 | 名稱有前後空白、名稱全為空白；SAVE 的檔案內容；LOAD 後 `NEXT_BATCH` 延續（批次賣完也不從剩餘批次推算） | Pass |
| T2 | 結帳檢查順序（INSUFFICIENT 早於後面商品的 NO_PRICE）、失敗後庫存不變且購物車關閉、ADD 先查購物車、關閉後重用購物車 ID、LOAD/IMPORT 開檔失敗時購物車與資料不變 | Pass |
| T3 | 贈品同分取 ID 小者、每個贈品重新選擇、促銷四捨五入（5×3×33% = 4.95 → 5）、未達門檻不打折、LOAD 成功後購物車關閉 | Pass |
| T4 | FIFO 跨三個批次、「價格 − 成本」為負仍可當贈品、未定價商品不會被選為贈品、利潤為負 | Pass |

其他檢查：
- 用 `-Wpedantic -Wshadow -Wconversion` 額外編譯，沒有警告。
- 用 `-fsanitize=address,undefined` 跑全部 14 個測試，沒有記憶體錯誤、未定義行為或記憶體洩漏。
- 輸入改成 Windows 換行（CRLF）時輸出相同。

Known issues: None known.

## 5. Problems and Fixes

### Problem 1: 自己測試的預期值算錯

- **Problem:** T3 一開始失敗，程式輸出 `PROFIT 2470`，預期寫的是 `2770`。
- **Cause:** 手算時漏減了一部分贈品成本；正確是 3000 − 300 − (50 + 90 + 90) = 2470，程式是對的。
- **Fix:** 修正 `mytests/T3/expected_output.txt`。這也提醒測試的預期值本身需要再驗算。

### Problem 2: 失敗的 IMPORT / LOAD 不能改到任何資料

- **Problem:** 規格要求失敗的指令「不改變任何資料」。如果 LOAD 邊讀邊建立節點，讀到一半出錯就會留下新舊混雜的資料。
- **Cause:** 直接修改現有的 `Store`。
- **Fix:** `fileio.c: cmd_load()` 先解析進新的 `Store loaded`，成功後才替換；`store.c: cmd_import()` 先把整個檔案讀進 `Pending` 串列，讀完才套用。

<如果你自己在理解或修改程式時遇到其他問題，請加在這裡>

## 6. AI Usage

| Item | Content |
| --- | --- |
| AI tools used | Claude Code（Claude Opus 5.5） |
| Overall amount | <請依實際情況修改> 程式碼（`main.c`, `store.c/h`, `cart.c/h`, `fileio.c/h`）、自己的測試 `mytests/` 與本報告初稿由 AI 產生；我負責下指令、閱讀與理解程式碼、檢查結果。 |

| # | What you used it for | What you adopted, changed or rejected | How you verified it |
| --- | --- | --- | --- |
| 1 | 閱讀 assignment.pdf 並整理需求 | 採用；我要求它補上第一次整理漏掉的細節（AI 使用規定、Demo 評分重點、範例等） | 對照 assignment.pdf 原文 |
| 2 | 撰寫整個程式（模組切分、linked list、FIFO、結帳、SAVE/LOAD） | <請填寫：你採用或修改了哪些部分> | `./checker` 10/10 通過；自己的 4 組測試；AddressSanitizer 檢查記憶體 |
| 3 | 設計邊界測試並手算預期輸出 | 採用；其中一個預期值算錯，已修正 | 重新手算後與程式輸出比對 |
| 4 | 撰寫報告初稿 | <請填寫：你改寫了哪些內容> | 逐段對照程式碼確認描述正確 |
