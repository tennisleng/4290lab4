# Memory System Simulator

A cache and DRAM memory hierarchy simulator implemented in C++.

## Overview

This project simulates a complete memory system with cache and DRAM components, modeling the behavior of modern computer memory hierarchies. It demonstrates understanding of computer architecture concepts including cache policies, memory access patterns, and performance optimization.

## Tech Stack

- **C++** - Core simulation logic
- **Makefile** - Build automation
- **Memory Architecture** - Cache, DRAM modeling

## Features

- Multi-level cache simulation
- DRAM timing and access modeling
- Memory access pattern analysis
- Performance metrics calculation

## Project Structure

```
|-- cache.cpp/h     # Cache implementation
|-- core.cpp/h      # Core simulation logic
|-- dram.cpp/h      # DRAM memory model
|-- memsys.cpp/h    # Memory system controller
|-- sim.cpp         # Main simulation driver
|-- Makefile        # Build configuration
```

## Building

```bash
make
./sim
```

## Learning Outcomes

- Computer architecture fundamentals
- Cache hierarchy design
- Memory system optimization
- C++ systems programming
