FROM python:3.11-slim

WORKDIR /app

# Install C++20 compiler
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ \
    && rm -rf /var/lib/apt/lists/*

# Install Python dependencies first (cached layer)
COPY python/requirements.txt python/requirements.txt
RUN pip install --no-cache-dir -r python/requirements.txt

# Copy C++ source, sample data, and Python dashboard
COPY include/ include/
COPY src/ src/
COPY data/ data/
COPY python/ python/

# Build C++20 backtester binary
RUN mkdir -p build && g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude \
    src/core/types.cpp \
    src/data/csv_bar_feed.cpp \
    src/execution/simulator.cpp \
    src/portfolio/portfolio.cpp \
    src/portfolio/metrics.cpp \
    src/engine/backtest_engine.cpp \
    src/main.cpp \
    -o build/backtester

EXPOSE 8501

CMD ["sh", "-c", "streamlit run python/dashboard.py --server.port=${PORT:-8501} --server.address=0.0.0.0 --server.headless=true"]
