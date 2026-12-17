# KRON

An on-premise SIEM written in Rust, built for Indian organizations and their compliance needs (CERT-In, RBI, DPDP Act, SEBI CSCRF).

KRON collects security events from endpoints, syslog and HTTP sources, normalizes and enriches them, runs SIGMA rules, IOC matching and ONNX-based anomaly scoring on the stream, and sends deduplicated alerts over WhatsApp, SMS and email. It ships in two editions built from one set of shared crates: **Nano**, a single binary on DuckDB for small sites, and **Standard**, a multi-service deployment on ClickHouse and Redpanda. A Flutter app gives on-call analysts alerts and response approvals on their phones.

> Status: active development (v0.1.0). The `qa` branch is the default and holds the current multi-workspace layout. `main` still points to an older single-workspace version.

## Components

**Shared crates (`kron-core/`)**

| Crate | Role |
|---|---|
| `kron-types` | Shared domain types (`KronEvent`, `KronAlert`, `TenantId`), config and errors |
| `kron-bus` | Message bus abstraction: embedded disk-backed WAL, or Redpanda via the `redpanda` feature |
| `kron-storage` | Storage trait over DuckDB, or ClickHouse via the `clickhouse-backend` feature |
| `kron-auth` | JWT (RS256), Argon2id password hashing, TOTP MFA, RBAC, brute-force lockout |
| `kron-ai` | ONNX inference for anomaly, UEBA, beaconing and exfiltration scoring (models are loaded at runtime, not bundled) |
| `kron-collector` | Event intake over gRPC (agents), HTTP batch and syslog UDP/TCP |
| `kron-normalizer` | CEF, LEEF and JSON parsing, deduplication, GeoIP and asset enrichment |
| `kron-stream` | Detection: SIGMA rule engine, IOC bloom filter, MITRE mapping, risk scoring |
| `kron-alert` | Alert assembly, deduplication, narrative text, rate-limited WhatsApp/SMS/email dispatch |
| `kron-query-api` | Axum REST and WebSocket API under `/api/v1` (events, alerts, rules, assets, tenants) |

Each service crate is both a library and a thin binary, so the same code runs as separate processes (Standard) or as tasks inside one process (Nano).

**Editions**

- **`kron-nano/`** — `kron-nano` runs collector, normalizer, stream, alert and query API as Tokio tasks in one process, with DuckDB storage and the embedded WAL bus. It refuses to start unless the config sets `mode = "nano"`. `kron-nano-setup` is a Windows installer that embeds the binary, generates JWT keys, writes the config, opens firewall ports and registers a Windows service.
- **`kron-standard/`** — Standard-tier crates that build against kron-core with ClickHouse enabled:
  - `kron-agent`: endpoint agent that collects process, network, file and auth events with eBPF on Linux (via `aya`) and ships them to the collector over gRPC
  - `kron-compliance`: report and evidence generation for CERT-In, RBI, DPDP Act and SEBI CSCRF
  - `kron-ctl`: admin CLI (`health`, `events query|tail`, `agents list|create`, `storage stats`, `migration`)
  - `kron-soar`: playbook engine for automated response (currently a stub)

Nano and Standard are separate Cargo workspaces on purpose. Cargo unifies features inside a workspace, so keeping them apart guarantees that ClickHouse and librdkafka are never compiled into the Nano binary.

**Mobile (`kron-mobile/`)** — Flutter app with screens for login (with TOTP), alert list and detail, SOAR approval (biometric confirmation) and on-call. It talks to `kron-query-api` and receives push notifications through Firebase Cloud Messaging.

## Architecture

```mermaid
flowchart LR
    A[kron-agent<br/>eBPF] -- gRPC --> C
    S[Syslog / HTTP sources] --> C
    C[kron-collector] -- kron.raw.tenant --> N[kron-normalizer]
    N -- kron.enriched.tenant --> ST[kron-stream<br/>SIGMA, IOC, ONNX]
    ST -- kron.alerts.tenant --> AL[kron-alert]
    AL --> W[WhatsApp / SMS / email]
    N -- events --> DB[(DuckDB or ClickHouse)]
    AL -- alerts --> DB
    DB --> Q[kron-query-api<br/>REST + WebSocket]
    Q --> M[kron-mobile]
    Q --> CTL[kron-ctl]
```

Services talk through per-tenant topics on the bus (`kron.raw.*`, `kron.enriched.*`, `kron.alerts.*`, plus `kron.audit` and dead-letter topics). In Nano the bus is an embedded write-ahead log on local disk; in Standard it is Redpanda.

| | Nano | Standard |
|---|---|---|
| Process model | One binary, all services as Tokio tasks | One container per service |
| Storage | DuckDB (embedded) | ClickHouse |
| Bus | Embedded WAL | Redpanda |
| Extras | Windows installer, Linux install script | Endpoint agent, compliance reports, CLI |

The product docs list sizing targets for each tier (for example, Nano for about 50 endpoints and 1K events per second on 8 GB RAM). These are design targets, not measured benchmarks.

## Tech stack

- **Language:** Rust 2021 (MSRV 1.75), `unsafe_code = "forbid"`, Clippy pedantic with `unwrap`/`expect`/`panic` denied
- **Async and networking:** Tokio, Axum 0.7, Tower, Tonic (gRPC), rustls
- **Storage:** DuckDB (bundled), ClickHouse (optional)
- **Messaging:** embedded WAL, Redpanda via `rdkafka` (optional)
- **Security:** jsonwebtoken, argon2, totp-rs, sha2
- **Detection and ML:** custom SIGMA compiler and evaluator, xxHash bloom filters, ONNX Runtime (`ort`), MaxMind GeoIP
- **Observability:** `tracing` with JSON logs, Prometheus metrics, Grafana
- **Endpoint:** `aya` (eBPF)
- **Mobile:** Flutter, Riverpod, go_router, dio, flutter_secure_storage, local_auth, Firebase Messaging

## Getting started

Prerequisites: a recent stable Rust toolchain and CMake (needed for the bundled DuckDB build). The Redpanda feature also needs libssl and CMake.

The three Rust workspaces reference each other by relative path, so keep this directory layout and build from inside each workspace.

```bash
git clone https://github.com/Hardik364/Kron.git
cd Kron

# Shared crates: build and test
cd kron-core
cargo build
cargo test

# Nano: single binary
cd ../kron-nano
cargo build --release -p kron-nano
```

To run Nano, copy `kron-nano/deploy/nano/kron-nano.default.toml`, fill in the JWT key paths and any notification settings, and point the binary at it:

```bash
KRON_CONFIG=/etc/kron/kron.toml ./target/release/kron-nano
```

With the default config, the API listens on `:8080`, gRPC intake on `:50051`, HTTP intake on `:8081`, and syslog on `:514/udp` and `:6514/tcp`.

Standard tier crates:

```bash
cd kron-standard
cargo build --release
cargo run -p kron-ctl -- health
```

Compose files for the Standard stack (ClickHouse, Redpanda, services, Prometheus, Grafana) are in `kron-standard/deploy/standard/` and `kron-standard/deploy/compose/`. Secrets such as `CLICKHOUSE_PASSWORD` come from a `.env` file.

Mobile app:

```bash
cd kron-mobile
flutter pub get
flutter pub run build_runner build --delete-conflicting-outputs
flutter run
```

## Repository structure

```
Kron/
├── kron-core/       Shared Rust workspace (10 crates)
├── kron-nano/       Single-binary edition + Windows installer, deploy/nano/
├── kron-standard/   Standard-tier workspace (agent, compliance, ctl, soar), deploy/
├── kron-mobile/     Flutter app for analysts
├── kron-docs/       Product, architecture and engineering docs
└── CHANGES.md       Notes on the move to the multi-workspace layout
```

## Documentation

Detailed docs live in [`kron-docs/`](kron-docs/):

- [`docs/Architecture.md`](kron-docs/docs/Architecture.md), [`docs/TechStack.md`](kron-docs/docs/TechStack.md), [`docs/Database.md`](kron-docs/docs/Database.md)
- [`docs/API.md`](kron-docs/docs/API.md), [`docs/Security.md`](kron-docs/docs/Security.md), [`docs/Deployment.md`](kron-docs/docs/Deployment.md)
- [`docs/Features.md`](kron-docs/docs/Features.md), [`docs/Roadmap.md`](kron-docs/docs/Roadmap.md), [`docs/runbooks/`](kron-docs/docs/runbooks/)
- [`engineering/DECISIONS.md`](kron-docs/engineering/DECISIONS.md) (architecture decision records) and [`engineering/PHASES.md`](kron-docs/engineering/PHASES.md)

Some docs, including `docs/GETTING_STARTED.md`, still describe the earlier single-workspace layout.

## Contributors

Built by Hardik Bajaj ([@Hardik364](https://github.com/Hardik364)).
