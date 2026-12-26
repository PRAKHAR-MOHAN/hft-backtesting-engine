# High-Performance Algorithmic Trading Backtesting Engine

![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![Python](https://img.shields.io/badge/Python-3.11%2B-3776AB?logo=python&logoColor=white)
![Streamlit](https://img.shields.io/badge/Dashboard-Streamlit-FF4B4B?logo=streamlit&logoColor=white)
![Docker](https://img.shields.io/badge/Docker-Ready-2496ED?logo=docker&logoColor=white)
![Tests](https://img.shields.io/badge/Unit%20Tests-13%20Passed-2EA44F)

An **event-driven, deterministic C++20 backtesting engine** (~15.57M events/sec) paired with a **Python analysis suite and Streamlit dashboard**. Built to model realistic market microstructure—strict causality (zero look-ahead bias), configurable latency, partial fills, multi-model slippage, and transaction costs—while keeping 100% of trading calculations inside the C++ core.

---

## Key Engineering Features

- **Strict Causality (Zero Look-Ahead Bias):** Orders generated from bar $t$ are stamped with `active_at = max(t + latency, ...)` and enforced by `ExecutionSimulator` (`bar.timestamp > order.timestamp`), preventing same-bar fills.
- **Deterministic Multi-Symbol Replay:** `CSVBarFeed` merges multiple symbol streams via a min-heap ordered by `(timestamp, symbol_id)`, and `EventQueue` uses `(timestamp, sequence_id)` for reproducible tie-breaking.
- **Tick-Extensible Data Model:** `MarketEvent` wraps `std::variant<BarData, TickData>`, avoiding virtual dispatch overhead in the hot loop while remaining ready for L1 quote/trade replay.
- **Realistic Execution Simulator:**
  - **Order Types:** Market, Limit (price-improved at open if favorable), and Stop orders.
  - **Partial Fills:** Volume-constrained execution via `max_participation_rate * bar.volume` with resting remainder carried across bars.
  - **Slippage Models:** `FixedSlippage` ($\$/\text{share}$), `PercentageSlippage` ($\text{bps}$), and `VolumeBasedSlippage` ($\propto \sqrt{\text{fill\_qty} / \text{bar\_volume}}$).
  - **Transaction Costs:** Configurable bid-ask spread ($\text{bps}$), per-share & percentage commissions with minimum commission floor, and exchange fees.
- **Single Source of Truth:** All execution, portfolio accounting, and risk metrics run in C++20; Python only consumes exported CSV/JSON artifacts.

---

## System Architecture

```mermaid
flowchart LR
    Feed["CSVBarFeed / IDataFeed"] -->|"MarketEvent (t, sym)"| Queue["EventQueue (min-heap)"]
    Queue -->|"1. Resting orders"| Sim["ExecutionSimulator"]
    Sim -->|"FillEvent (t >= t_order + latency)"| Port["Portfolio & Risk"]
    Queue -->|"2. Bar close mark-to-market"| Port
    Queue -->|"3. MarketEvent"| Strat["IStrategy"]
    Strat -->|"SignalEvent"| Port
    Port -->|"OrderEvent"| Sim
    Port -->|"EquityPoint & TradeRecord"| Export["CSV / JSON Exporter"]
    Export --> Py["Python Charts & Streamlit UI"]
```

---

## Implemented Strategies & Metrics

### Strategies (`include/bt/strategy/`)
| Strategy | Class | Signal Logic |
| :--- | :--- | :--- |
| **Buy & Hold** | `BuyAndHoldStrategy` | Benchmark: enters `Long` on the first bar per symbol and holds |
| **MA Crossover** | `MovingAverageCrossoverStrategy` | Rolling $O(1)$ SMA(`fast`, `slow`): `Long` when $\text{SMA}_{\text{fast}} > \text{SMA}_{\text{slow}}$, else `Flat` |
| **Mean Reversion** | `MeanReversionStrategy` | Bollinger Z-score over `window`: `Long` when $z < -\text{entry\_z}$, `Short` when $z > \text{entry\_z}$, `Flat` when $\|z\| \le \text{exit\_z}$ |
| **Momentum** | `MomentumStrategy` | Lookback return over `window`: `Long` when $r > \text{threshold}$, `Short` when $r < -\text{threshold}$, else `Flat` |

### Portfolio & Risk Metrics (`include/bt/portfolio/`)
- **PnL & Returns:** Realized PnL (average-cost basis), Unrealized PnL, Total Return, Annualized Return (CAGR).
- **Risk-Adjusted:** Annualized Volatility, Sharpe Ratio, Sortino Ratio (downside deviation).
- **Drawdown & Trading:** Maximum Drawdown (\$ and \%), Max Drawdown Duration (days), Win Rate (on closing trades), Turnover, and itemized Commission / Fees / Slippage.

---

## Observed Benchmarks & Sample Results

### 1. C++20 Engine Throughput (`bt_benchmark.exe`, `-O2`)
Measured on 200,000 synthetic bars (4 symbols × 50,000 bars) running `MovingAverageCrossoverStrategy(10, 30)`:

| Metric | Observed Result |
| :--- | :--- |
| **Market Bars Replayed** | 200,000 |
| **Total Events Processed** | 221,184 (5,596 trades executed) |
| **Wall-Clock Elapsed** | 14.20 ms |
| **Throughput** | **15,574,692.81 events/sec** (~14.08M bars/sec) |
| **Average Latency / Event** | **64.21 ns** |

### 2. Multi-Symbol Strategy Comparison (`AAPL_252.csv` + `MSFT_252.csv`, \$100,000 Capital)
Generated via `python python/analyze.py` (2 bps spread, 5 bps commission, 2 bps slippage):

| Strategy | Final Equity | Total Return | Sharpe Ratio | Max Drawdown | Total Trades |
| :--- | :---: | :---: | :---: | :---: | :---: |
| `buy_and_hold` | \$123,609.16 | +23.61% | 1.472 | 17.77% | 2 |
| `ma_crossover` | \$119,402.06 | +19.40% | **1.540** | **10.53%** | 17 |
| `momentum` | \$114,234.15 | +14.23% | 0.993 | 13.66% | 76 |
| `mean_reversion` | \$80,718.53 | -19.28% | -1.504 | 26.63% | 41 |

---

## Project Structure

```text
HFT_Project/
├── CMakeLists.txt                # C++20 CMake build & CTest configuration
├── Dockerfile                    # Container build (g++ C++20 + Streamlit)
├── .dockerignore
├── .gitignore
├── data/                         # Sample OHLCV CSV datasets (10-bar & 252-bar)
├── include/bt/
│   ├── core/                     # types.hpp, events.hpp, event_queue.hpp
│   ├── data/                     # data_feed.hpp (IDataFeed, CSVBarFeed)
│   ├── execution/                # slippage.hpp, cost_model.hpp, simulator.hpp
│   ├── strategy/                 # strategy.hpp + 4 strategy implementations
│   ├── portfolio/                # portfolio.hpp, metrics.hpp
│   └── engine/                   # backtest_engine.hpp
├── src/                          # C++20 implementations + main.cpp CLI
├── tests/                        # Unit tests (13 test cases across 4 suites)
├── benchmarks/                   # Engine throughput benchmark
└── python/
    ├── requirements.txt
    ├── analyze.py                # Offline multi-strategy comparison & charts
    └── dashboard.py              # Interactive Streamlit web dashboard
```

---

## Quickstart

### 1. Build & Run C++20 Engine + Unit Tests

**Option A — CMake:**
```powershell
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

**Option B — `g++` directly (MSYS2 / MinGW / Linux):**
```powershell
# Run all 13 unit tests
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude src/core/types.cpp src/data/csv_bar_feed.cpp src/execution/simulator.cpp src/portfolio/portfolio.cpp src/portfolio/metrics.cpp src/engine/backtest_engine.cpp tests/test_main.cpp tests/test_milestone1.cpp tests/test_milestone2.cpp tests/test_milestone3.cpp tests/test_milestone4.cpp -o build/bt_tests
./build/bt_tests

# Build CLI backtester
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude src/core/types.cpp src/data/csv_bar_feed.cpp src/execution/simulator.cpp src/portfolio/portfolio.cpp src/portfolio/metrics.cpp src/engine/backtest_engine.cpp src/main.cpp -o build/backtester

# Build & run throughput benchmark
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude src/core/types.cpp src/data/csv_bar_feed.cpp src/execution/simulator.cpp src/portfolio/portfolio.cpp src/portfolio/metrics.cpp src/engine/backtest_engine.cpp benchmarks/benchmark_engine.cpp -o build/bt_benchmark
./build/bt_benchmark
```

### 2. CLI Usage Example
```powershell
./build/backtester --strategy ma_crossover --symbol AAPL=data/AAPL_252.csv --symbol MSFT=data/MSFT_252.csv --capital 100000 --slippage-type pct --slippage 0.0002 --commission-rate 0.0005 --spread-bps 2.0 --out-dir output
```

### 3. Python Analysis & Streamlit Dashboard
```powershell
pip install -r python/requirements.txt

# Generate strategy comparison plot (output/charts/strategy_comparison.png)
python python/analyze.py

# Launch interactive web dashboard
streamlit run python/dashboard.py
```

### 4. Docker Deployment
```bash
docker build -t hft-backtester .
docker run -p 8501:8501 hft-backtester
```

---

## Known Limitations

1. **Bar-Level Intrabar Ordering:** OHLCV bars do not record whether `high` or `low` occurred first within a bar.
2. **Volume-Participation Fills:** Partial fills are capped by `max_participation_rate * bar.volume` rather than L2/L3 order book queue priority.
3. **No Borrow Fees or Corporate Actions:** Short positions do not accrue borrow/financing costs, and input CSVs are assumed to be split- and dividend-adjusted.
4. **Synchronous Bar Loop:** `BacktestEngine` resolves immediate bar events before advancing timestamps; sub-bar latency with tick data will benefit from a unified cross-timestamp event heap.
