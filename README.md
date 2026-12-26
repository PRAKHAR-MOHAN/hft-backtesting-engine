# High-Performance Algorithmic Trading Backtesting Engine (C++20 + Python)

An event-driven, deterministic C++20 backtesting engine with a Python analysis layer and Streamlit dashboard.

## Architecture

```
[CSV / Data Feed] ──► [EventQueue (min-heap)]
                             │
                             ▼
[MarketEvent] ──► [IStrategy] ──► [SignalEvent] ──► [Portfolio] ──► [OrderEvent]
      ▲                                                                    │
      └────────────── [FillEvent] ◄── [ExecutionSimulator] ◄───────────────┘
```

- **Strict Causality (Zero Look-Ahead Bias):** Orders generated from bar $t$ cannot fill on bar $t$; they are eligible no earlier than bar $t + 1$ (plus any configured latency).
- **Deterministic Replay:** Multi-symbol bars are merged in `(timestamp, symbol_id)` order, and `EventQueue` uses `(timestamp, sequence_id)` for reproducible tie-breaking.
- **Tick-Extensible Data Model:** `MarketEvent` wraps `std::variant<BarData, TickData>`, avoiding virtual dispatch in the hot loop while remaining ready for L1 tick/quote feeds.
- **Single Source of Truth:** All execution, slippage, transaction cost, accounting, and performance metric calculations run in C++20. Python only visualizes exported CSV/JSON outputs.

## Project Structure

```text
HFT_Project/
├── CMakeLists.txt
├── README.md
├── data/                         # Sample OHLCV CSV datasets
├── include/bt/
│   ├── core/                     # types.hpp, events.hpp, event_queue.hpp
│   ├── data/                     # data_feed.hpp (IDataFeed, CSVBarFeed)
│   ├── execution/                # slippage.hpp, cost_model.hpp, simulator.hpp
│   ├── strategy/                 # strategy.hpp, buy_and_hold, ma_crossover, mean_reversion, momentum
│   ├── portfolio/                # portfolio.hpp, metrics.hpp
│   └── engine/                   # backtest_engine.hpp
├── src/                          # Implementations + main.cpp CLI
├── tests/                        # Unit tests (13 test cases)
├── benchmarks/                   # Throughput benchmark (events/sec)
└── python/
    ├── requirements.txt
    ├── analyze.py                # Generates strategy comparison plots & CSV
    └── dashboard.py              # Local Streamlit web dashboard
```

## Setup & Build

### 1. Build C++20 Engine & Tests

**Using CMake (if installed):**
```powershell
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

**Using `g++` directly (MSYS2 / MinGW):**
```powershell
# Unit tests
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude src/core/types.cpp src/data/csv_bar_feed.cpp src/execution/simulator.cpp src/portfolio/portfolio.cpp src/portfolio/metrics.cpp src/engine/backtest_engine.cpp tests/test_main.cpp tests/test_milestone1.cpp tests/test_milestone2.cpp tests/test_milestone3.cpp tests/test_milestone4.cpp -o build/bt_tests.exe
.\build\bt_tests.exe

# CLI backtester
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude src/core/types.cpp src/data/csv_bar_feed.cpp src/execution/simulator.cpp src/portfolio/portfolio.cpp src/portfolio/metrics.cpp src/engine/backtest_engine.cpp src/main.cpp -o build/backtester.exe

# Throughput benchmark
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude src/core/types.cpp src/data/csv_bar_feed.cpp src/execution/simulator.cpp src/portfolio/portfolio.cpp src/portfolio/metrics.cpp src/engine/backtest_engine.cpp benchmarks/benchmark_engine.cpp -o build/bt_benchmark.exe
.\build\bt_benchmark.exe
```

### 2. Python Environment (Analysis & Dashboard)

```powershell
pip install -r python/requirements.txt
```

Run offline strategy comparison charts:
```powershell
python python/analyze.py
```

Launch the local Streamlit dashboard:
```powershell
streamlit run python/dashboard.py
```

## Sample Results

### Engine Throughput Benchmark (`bt_benchmark.exe`, `-O2`)
- **Dataset:** 200,000 synthetic bars (4 symbols × 50,000 bars)
- **Total Events Processed:** 221,184 (5,596 trades executed)
- **Elapsed Time:** 14.20 ms
- **Throughput:** ~15.57 million events/sec (~64.2 ns/event)

### CLI Backtest (`ma_crossover` on `AAPL_252.csv` + `MSFT_252.csv`, $100,000 capital)
- **Final Equity:** $119,402.06 (+19.40% total return, 20.26% annualized)
- **Sharpe Ratio:** 1.540 | **Sortino Ratio:** 2.404
- **Max Drawdown:** $13,836.38 (10.53%)
- **Total Trades:** 17 (50.00% win rate) | **Total Transaction Costs:** $666.06

## Limitations

1. **Bar-Level Intrabar Ordering:** Without tick data, OHLCV bars cannot distinguish whether `high` or `low` occurred first within the same bar.
2. **No Order Book Queue Priority:** Partial fills use bar volume participation (`max_participation_rate * bar.volume`) rather than L2/L3 queue position simulation.
3. **No Margin/Borrow Fees or Corporate Actions:** Short positions do not accrue borrow costs, and CSV inputs are assumed to be split/dividend-adjusted.
4. **Synchronous Bar Loop:** `BacktestEngine` currently processes one bar's immediate fills/signals/orders before advancing to the next timestamp; sub-bar latency models will benefit from a unified cross-bar event heap when tick data is enabled.
