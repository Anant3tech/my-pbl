/*
 * ══════════════════════════════════════════════════════
 *   LIFEFLOW BLOOD BANK — Node.js + C++ Integrated Server
 *
 *   HOW IT WORKS:
 *   1. Server keeps blood inventory in memory (db.inventory)
 *   2. When /api/request or /api/allocate is called:
 *        → Writes inventory.txt  (C++ reads this)
 *        → Writes input.txt      (C++ reads patient data)
 *        → Compiles blood_bank.cpp using g++
 *        → Runs ./blood_bank     (C++ processes everything)
 *        → Reads output.txt      (C++ wrote results here)
 *        → Returns results to frontend as JSON
 * ══════════════════════════════════════════════════════
 */

const express      = require('express');
const cors         = require('cors');
const path         = require('path');
const fs           = require('fs');
const { execSync } = require('child_process');

const app  = express();
const PORT = 3000;

app.use(express.json());
app.use(cors());
app.use(express.static(__dirname));

// ── IN-MEMORY DATABASE ────────────────────────────────
const db = {
  patients: [
    {
      id:'LF001', name:'Demo Patient', email:'demo@lifeflow.com',
      password:'demo1234', bloodGroup:'B+', age:28,
      phone:'9876543210', hospital:'City Hospital',
      joinedDate:'01/01/2025'
    }
  ],
  // Matches C++ struct Blood { string group; int units; int expiry; }
  inventory: [
    { group:'A+',  units:18, expiry:30, capacity:30 },
    { group:'A-',  units:7,  expiry:25, capacity:20 },
    { group:'B+',  units:22, expiry:45, capacity:30 },
    { group:'B-',  units:5,  expiry:20, capacity:20 },
    { group:'AB+', units:9,  expiry:35, capacity:20 },
    { group:'AB-', units:3,  expiry:15, capacity:15 },
    { group:'O+',  units:25, expiry:50, capacity:35 },
    { group:'O-',  units:11, expiry:28, capacity:25 },
  ],
  donations: [],
  requests:  [],
  lastResults: [],
};

// ── OS DETECTION ──────────────────────────────────────
const isWindows  = process.platform === 'win32';
const exeName    = isWindows ? 'blood_bank.exe' : './blood_bank';
const compileCmd = isWindows
  ? 'g++ blood_bank.cpp -o blood_bank.exe'
  : 'g++ blood_bank.cpp -o blood_bank';

// ════════════════════════════════════════════════════════
// C++ FILE I/O HELPERS
// ════════════════════════════════════════════════════════

// Write inventory.txt — C++ loadInventory() reads this
// Format: group units expiry
function writeInventoryFile() {
  const content = db.inventory
    .map(b => `${b.group} ${b.units} ${b.expiry}`)
    .join('\n');
  fs.writeFileSync(path.join(__dirname, 'inventory.txt'), content, 'utf8');
  console.log('[FILE] inventory.txt written');
}

// Write input.txt — C++ loadPatients() reads this
// Format: name bloodGroup priority requiredUnits donations
// NOTE: name must have no spaces (we use underscore)
function writeInputFile(patients) {
  const content = patients
    .map(p => [
      p.name.replace(/\s+/g, '_'),
      p.bloodGroup,
      p.priority,
      p.requiredUnits,
      p.donations
    ].join(' '))
    .join('\n');
  fs.writeFileSync(path.join(__dirname, 'input.txt'), content, 'utf8');
  console.log('[FILE] input.txt written');
}

// Compile blood_bank.cpp → binary
function compileCpp() {
  try {
    const cppPath = path.join(__dirname, 'blood_bank.cpp');
    const exePath = path.join(__dirname, isWindows ? 'blood_bank.exe' : 'blood_bank');

    // Skip compile only if binary is newer than source
    if (fs.existsSync(exePath)) {
      const cppTime = fs.statSync(cppPath).mtimeMs;
      const exeTime = fs.statSync(exePath).mtimeMs;
      if (exeTime > cppTime) {
        console.log('[C++] Binary up to date, skipping compile.');
        return true;
      }
    }

    console.log('[C++] Compiling blood_bank.cpp...');
    execSync(compileCmd, { cwd: __dirname, stdio: 'pipe' });
    console.log('[C++] Compilation OK');
    return true;
  } catch (e) {
    console.error('[C++] Compile error:', e.message);
    if (e.stderr) console.error('[C++] stderr:', e.stderr.toString());
    console.error('[HINT] Make sure g++ is installed: run "g++ --version" in terminal');
    return false;
  }
}

// Run the compiled binary — pass FULL ABSOLUTE PATHS as arguments
// This fixes the "output.txt not found" error on Windows
// because C++ uses these paths directly instead of relative paths
function runCpp() {
  try {
    const invPath = path.join(__dirname, 'inventory.txt');
    const inpPath = path.join(__dirname, 'input.txt');
    const outPath = path.join(__dirname, 'output.txt');

    // Wrap paths in quotes to handle spaces in directory names (e.g. OneDrive)
    const cmd = isWindows
      ? `blood_bank.exe "${invPath}" "${inpPath}" "${outPath}"`
      : `./blood_bank "${invPath}" "${inpPath}" "${outPath}"`;

    console.log('[C++] Running:', cmd);
    execSync(cmd, { cwd: __dirname, stdio: 'pipe' });
    console.log('[C++] Execution OK');
    return true;
  } catch (e) {
    console.error('[C++] Run error:', e.message);
    if (e.stderr) console.error('[C++] stderr:', e.stderr.toString());
    return false;
  }
}

// Parse output.txt — C++ process() writes this
// Format per line: Name | Blood | Given | Status
// Handles Windows \r\n and extra whitespace
function readOutputFile() {
  try {
    const raw = fs.readFileSync(path.join(__dirname, 'output.txt'), 'utf8');
    console.log('[FILE] output.txt raw content:');
    console.log(raw);

    const lines = raw
      .replace(/\r/g, '')   // remove Windows carriage returns
      .split('\n')
      .map(l => l.trim())
      .filter(l => l.length > 0 && l.includes('|'));

    const results = [];
    for (const line of lines) {
      // Skip header lines
      if (line.startsWith('Name') || line.startsWith('-') || line.startsWith('=')) continue;

      const parts = line.split('|').map(s => s.trim());
      if (parts.length < 4) continue;

      const name   = parts[0].replace(/_/g, ' ');
      const blood  = parts[1];
      const given  = parseInt(parts[2]) || 0;
      const status = parts[3].replace(/\r/g, '').trim();

      if (!name || !blood) continue;

      results.push({ name, blood, given, status });
      console.log('[RESULT]', name, '|', blood, '|', given, '|', status);
    }

    console.log('[FILE] Total results parsed:', results.length);
    return results;
  } catch (e) {
    console.error('[FILE] Cannot read output.txt:', e.message);
    return [];
  }
}

// Read inventory_after.txt written by C++ after allocation
// This is the TRUE inventory state — C++ deducted from O- for B- patients etc.
// This fixes the bug where O- was reused even after being spent
function syncInventoryFromFile() {
  const afterPath = path.join(__dirname, 'inventory_after.txt');
  try {
    if (!fs.existsSync(afterPath)) {
      console.warn('[SYNC] inventory_after.txt not found — inventory not synced');
      return;
    }
    const raw = fs.readFileSync(afterPath, 'utf8')
      .replace(/\r/g, '')
      .trim();

    const lines = raw.split('\n').filter(l => l.trim().length > 0);
    console.log('[SYNC] Reading inventory_after.txt:');

    for (const line of lines) {
      const parts = line.trim().split(/\s+/);
      if (parts.length < 2) continue;
      const group = parts[0];
      const units = parseInt(parts[1]) || 0;
      const item  = db.inventory.find(b => b.group === group);
      if (item) {
        console.log('[SYNC]', group, ':', item.units, '->', units);
        item.units = units;  // use exact value from C++
      }
    }
    console.log('[SYNC] Inventory synced from C++ output');
  } catch (e) {
    console.error('[SYNC] Error reading inventory_after.txt:', e.message);
  }
}

// Full C++ pipeline: write files → compile → run → read results → sync inventory
function runCppPipeline(patients) {
  writeInventoryFile();
  writeInputFile(patients);

  const ok = compileCpp();
  if (!ok) return { success: false, message: 'g++ compile failed. Make sure g++ is installed. Run: g++ --version to check.' };

  const ran = runCpp();
  if (!ran) return { success: false, message: 'C++ execution failed. Check VS Code terminal for errors.' };

  const results = readOutputFile();

  // CRITICAL: sync inventory from C++ output — this correctly handles
  // O- being used for B- patients, partial allocations, etc.
  syncInventoryFromFile();

  db.lastResults = results;
  return { success: true, results };
}

// ════════════════════════════════════════════════════════
// API ROUTES
// ════════════════════════════════════════════════════════

// POST /api/signup
app.post('/api/signup', (req, res) => {
  const { name, age, email, phone, bloodGroup, password, hospital } = req.body;

  if (!name || !email || !password || !bloodGroup)
    return res.status(400).json({ success:false, message:'All fields required' });

  if (db.patients.find(p => p.email === email))
    return res.status(400).json({ success:false, message:'Email already registered' });

  const id = 'LF' + String(db.patients.length + 1).padStart(3, '0');
  const patient = { id, name, age, email, phone, bloodGroup, password, hospital,
    joinedDate: new Date().toLocaleDateString('en-IN') };

  db.patients.push(patient);
  console.log('[SIGNUP]', name, email, id);

  const { password:_, ...safe } = patient;
  return res.status(201).json({ success:true, message:`Welcome, ${name}!`, user:safe });
});

// POST /api/login
app.post('/api/login', (req, res) => {
  const { email, password } = req.body;
  const p = db.patients.find(x => x.email === email && x.password === password);
  if (!p) return res.status(401).json({ success:false, message:'Invalid email or password' });

  console.log('[LOGIN]', p.name);
  const { password:_, ...safe } = p;
  return res.json({ success:true, message:`Welcome back, ${p.name}!`, user:safe });
});

// GET /api/inventory
// Returns inventory sorted by expiry (mirrors C++ mergeSort by expiry)
app.get('/api/inventory', (req, res) => {
  const sorted = [...db.inventory].sort((a, b) => a.expiry - b.expiry);
  const total  = sorted.reduce((s, b) => s + b.units, 0);
  res.json({ success:true, inventory:sorted, totalUnits:total });
});

// POST /api/request  — single patient, runs full C++ pipeline
app.post('/api/request', (req, res) => {
  const { patientId, patientName, bloodGroup, units,
          urgency, hospital, doctor, notes, donations } = req.body;

  if (!patientName || !bloodGroup || !units || !urgency)
    return res.status(400).json({ success:false, message:'Missing required fields' });

  const cpp = runCppPipeline([{
    name: patientName,
    bloodGroup,
    priority:      parseInt(urgency)   || 1,
    requiredUnits: parseInt(units)     || 1,
    donations:     parseInt(donations) || 0,
  }]);

  if (!cpp.success)
    return res.status(500).json({ success:false, message: cpp.message });

  const r = cpp.results[0] || { blood: bloodGroup, given:0, status:'NONE' };

  const request = {
    id: 'REQ' + Date.now(), patientId, patientName, bloodGroup,
    units: parseInt(units), urgency: parseInt(urgency),
    hospital, doctor, notes,
    given: r.given, status: r.status,
    date: new Date().toLocaleDateString('en-IN'),
  };
  db.requests.push(request);

  const msg = r.status === 'FULL'
    ? `✓ Fully allocated ${r.given} unit(s) of ${bloodGroup}`
    : r.status === 'PARTIAL'
    ? `⚠ Partial: ${r.given} of ${units} unit(s) allocated`
    : `✗ ${bloodGroup} not available in stock`;

  return res.json({ success:true, message:msg, request });
});

// POST /api/allocate  — batch patients, runs full C++ pipeline
app.post('/api/allocate', (req, res) => {
  const { patients } = req.body;
  if (!patients || !patients.length)
    return res.status(400).json({ success:false, message:'No patients provided' });

  const cpp = runCppPipeline(patients);
  if (!cpp.success)
    return res.status(500).json({ success:false, message: cpp.message });

  return res.json({ success:true, results: cpp.results });
});

// POST /api/donate
app.post('/api/donate', (req, res) => {
  const { patientId, bloodGroup, units, centre, notes } = req.body;
  if (!patientId || !bloodGroup || !units)
    return res.status(400).json({ success:false, message:'Missing fields' });

  const donation = {
    id: 'DON' + Date.now(), patientId, bloodGroup,
    units: parseInt(units), centre, notes,
    date: new Date().toLocaleDateString('en-IN'),
  };
  db.donations.push(donation);

  // Add donated units to inventory
  const inv = db.inventory.find(b => b.group === bloodGroup);
  if (inv) inv.units = Math.min(inv.units + parseInt(units), inv.capacity);

  // Keep inventory.txt in sync
  writeInventoryFile();

  console.log('[DONATE]', patientId, bloodGroup, units);
  return res.json({ success:true, message:'Donation recorded! Thank you.', donation });
});

// GET /api/history/:patientId
app.get('/api/history/:patientId', (req, res) => {
  const id = req.params.patientId;
  res.json({
    success:   true,
    donations: db.donations.filter(d => d.patientId === id),
    requests:  db.requests.filter(r => r.patientId === id),
  });
});

// GET /api/last-results  — return last C++ output
app.get('/api/last-results', (req, res) => {
  res.json({ success:true, results: db.lastResults });
});

// GET /api/debug — shows raw output.txt content (for troubleshooting)
app.get('/api/debug', (req, res) => {
  try {
    const inv  = fs.existsSync(path.join(__dirname,'inventory.txt'))
      ? fs.readFileSync(path.join(__dirname,'inventory.txt'),'utf8') : 'NOT FOUND';
    const inp  = fs.existsSync(path.join(__dirname,'input.txt'))
      ? fs.readFileSync(path.join(__dirname,'input.txt'),'utf8') : 'NOT FOUND';
    const out  = fs.existsSync(path.join(__dirname,'output.txt'))
      ? fs.readFileSync(path.join(__dirname,'output.txt'),'utf8') : 'NOT FOUND';
    const parsed = readOutputFile();
    res.json({ inventory_txt: inv, input_txt: inp, output_txt: out, parsed_results: parsed });
  } catch(e) {
    res.json({ error: e.message });
  }
});

// GET /  — redirect to login
app.get('/', (req, res) => res.redirect('/login.html'));

// ── START ─────────────────────────────────────────────
app.listen(PORT, () => {
  console.log('\n╔══════════════════════════════════════════════╗');
  console.log('║    LifeFlow Blood Bank — Server Running      ║');
  console.log(`║    http://localhost:${PORT}                     ║`);
  console.log('╠══════════════════════════════════════════════╣');
  console.log('║  Login  → http://localhost:3000/login.html   ║');
  console.log('║  Signup → http://localhost:3000/signup.html  ║');
  console.log('╠══════════════════════════════════════════════╣');
  console.log('║  C++ Pipeline:                               ║');
  console.log('║  inventory.txt  ← written by Node           ║');
  console.log('║  input.txt      ← written by Node           ║');
  console.log('║  blood_bank.cpp → compiled by g++           ║');
  console.log('║  output.txt     → read by Node              ║');
  console.log('╚══════════════════════════════════════════════╝\n');

  // Write initial inventory.txt on startup
  writeInventoryFile();
  console.log('[INIT] inventory.txt ready.');
});