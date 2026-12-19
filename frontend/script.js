const API_URL = "http://localhost:8080";

// LOAD TOTAL INDEXED FILES
async function loadTotalFiles() {
    try {
        const response = await fetch(`${API_URL}/api/count`);
        const data = await response.json();

        if (response.ok) {
            document.getElementById("totalFiles").textContent =
                data.totalFiles;
        }
    } catch (error) {
        console.error("Count error:", error);
    }
}

loadTotalFiles();

// CHECK DATABASE CONNECTION
async function checkDatabase() {
    const status = document.getElementById("dbStatus");

    try {
        const response = await fetch(`${API_URL}/api/health`);
        const data = await response.json();

        if (response.ok && data.database === "connected") {
            status.textContent = "MySQL Database Connected";
            status.style.color = "green";
        } else {
            status.textContent = "Database Connection Failed";
            status.style.color = "red";
        }
    } catch (error) {
        status.textContent = "Connection Failed";
        status.style.color = "red";
    }
}

checkDatabase();

const scanBtn = document.getElementById("scanBtn");
const searchBtn = document.getElementById("searchBtn");

// SCAN FILES
scanBtn.addEventListener("click", async function () {
    const folderPath = document.getElementById("folderPath").value.trim();

    if (!folderPath) {
        alert("Please enter a folder path!");
        return;
    }

    try {
        const response = await fetch(
            `${API_URL}/api/scan?folderPath=${encodeURIComponent(folderPath)}`,
            { method: "POST" }
        );

        const data = await response.json();

        if (!response.ok) {
            alert(data.error || "Scan failed");
            return;
        }

        await loadTotalFiles();

        alert(
            `Scan complete!\nTotal scanned: ${data.totalScanned}\nInserted: ${data.inserted}\nUpdated: ${data.updated}`
        );

    } catch (error) {
        alert("Scan error: " + error.message);
        console.error(error);
    }
});

// OPEN FILE
async function openFile(filePath, button) {
    try {
        button.disabled = true;
        button.textContent = "Opening...";

        const response = await fetch(
            `${API_URL}/api/open?filePath=${encodeURIComponent(filePath)}`,
            { method: "POST" }
        );

        const data = await response.json();

        if (!response.ok) {
            alert(data.error || "Unable to open file.");
            return;
        }

        alert(data.message || "Open request sent successfully!");

    } catch (error) {
        alert("Open file error: " + error.message);
        console.error(error);
    } finally {
        button.disabled = false;
        button.textContent = "Open";
    }
}

// SEARCH FILES
searchBtn.addEventListener("click", async function () {
    const filename = document.getElementById("searchInput").value.trim();
    const fileType = document.getElementById("typeFilter").value.trim();
    const minSize = document.getElementById("minSize").value;
    const maxSize = document.getElementById("maxSize").value;

    const params = new URLSearchParams({
        filename,
        fileType,
        minSize,
        maxSize
    });

    try {
        const response = await fetch(
            `${API_URL}/api/search?${params.toString()}`
        );

        const data = await response.json();

        if (!response.ok) {
            alert(data.error || "Search failed");
            return;
        }

        const table = document.getElementById("fileTable");
        table.innerHTML = "";

        if (data.results.length === 0) {
            table.innerHTML =
                '<tr><td colspan="9">No files found.</td></tr>';
            return;
        }

        data.results.forEach(file => {
            const tr = document.createElement("tr");

            [
                file.fileName,
                file.filePath,
                file.extension,
                file.fileSize,
                file.modified,
                file.createdAt,
                file.accessedAt,
                file.fileHash
            ].forEach(value => {
                const td = document.createElement("td");
                td.textContent = value ?? "";
                tr.appendChild(td);
            });

            // OPEN BUTTON
            const openCell = document.createElement("td");

            const openBtn = document.createElement("button");
            openBtn.type = "button";
            openBtn.textContent = "Open";
            openBtn.className = "open-file-btn";

            openBtn.addEventListener("click", function () {
                openFile(file.filePath, openBtn);
            });

            openCell.appendChild(openBtn);
            tr.appendChild(openCell);

            table.appendChild(tr);
        });

    } catch (error) {
        alert("Search error: " + error.message);
        console.error(error);
    }
});