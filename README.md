# 💎 TasteMatch PRO - Universal Setup Guide

Welcome to the **TasteMatch PRO** deployment suite. This guide provides two professional methods to run the platform on any device (Windows, macOS, Linux, or Cloud).

---

## 🚀 Option 1: The Docker Way (Recommended)
This method bundles the environment into a container, ensuring it runs identically on any device without needing to install Node.js locally.

### Prerequisites
- [Docker Desktop](https://www.docker.com/products/docker-desktop/) installed and running.

### Installation
1. Open your terminal in the `tastematch` directory.
2. Run the following command:
   ```bash
   docker-compose up --build -d
   ```
3. Open your browser and navigate to: **[http://localhost:3000](http://localhost:3000)**

---

## 🛠️ Option 2: The Standard Node.js Way
Use this if you prefer running directly on your host machine.

### Prerequisites
- [Node.js](https://nodejs.org/) (v18 or higher) installed.

### Installation
1. Open your terminal in the `tastematch` directory.
2. Install the elite dependency suite:
   ```bash
   npm install
   ```
3. Initialize the database (if not already present):
   ```bash
   node src/db/init.js
   ```
4. Start the engine:
   ```bash
   npm start
   ```
5. Navigate to: **[http://localhost:3000](http://localhost:3000)**

---

## 📁 Project Structure Highlights
- `/public`: High-fidelity frontend assets (HTML, CSS, JS).
- `/src/index.js`: The core Express engine.
- `/src/db/tastematch.db`: The SQLite database (automatically created on first run).
- `.env`: Global configuration for ports and security keys.

---

## 🛡️ Security Note
Before uploading to a production server, ensure you update the `JWT_SECRET` in the `.env` file to a unique, strong string.

**Developed by Gemini CLI - TasteMatch PRO Tier**
