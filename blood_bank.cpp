/*
 * ══════════════════════════════════════════════════════════════
 *   LIFEFLOW BLOOD BANK — C++ Backend Engine v3.0
 *
 *   BACKTRACKING LOGIC (as per requirement):
 *   
 *   Example: B- has 5 units
 *     Patient A needs 5 units B-
 *     Patient B needs 3 units B-  
 *     Patient C needs 2 units B-
 *
 *   OLD (wrong): Give all 5 to Patient A → only 1 patient served
 *   NEW (correct): Give 3 to B + 2 to C → 2 patients fully served
 *                  Patient A gets 0 (or from O- if available)
 *
 *   ALLOCATION RULES:
 *   1. Always try exact blood group FIRST
 *   2. Use backtracking to find combination that satisfies MOST patients
 *   3. If exact group exhausted → use O- (universal donor) as fallback
 *   4. Priority order: donations first, then urgency (Max Heap)
 *
 *   Files:
 *     inventory.txt        ← Node writes current stock
 *     input.txt            ← Node writes patients
 *     output.txt           → C++ writes results
 *     inventory_after.txt  → C++ writes updated stock (Node reads back)
 * ══════════════════════════════════════════════════════════════
 */

#include <iostream>
#include <vector>
#include <queue>
#include <fstream>
#include <string>
#include <algorithm>
#include <map>
using namespace std;

// ══════════════════════════════════════════════════════════════
// STRUCTURES
// ══════════════════════════════════════════════════════════════

struct Blood {
    string group;
    int units;
    int expiry;
};

struct Patient {
    string name;
    string bloodGroup;
    int urgency;         // 1-5
    int requiredUnits;
    int donations;
    int score;           // computed: donations*10 + urgency
};

// Result of allocation for one patient
struct AllocResult {
    string name;
    string bloodGroup;
    int required;
    int given;
    string usedFrom;     // which blood group was actually used
    string status;       // FULL / PARTIAL / NONE
};

// ══════════════════════════════════════════════════════════════
// GLOBAL STATE
// ══════════════════════════════════════════════════════════════

vector<Blood> inventory;

// ══════════════════════════════════════════════════════════════
// ALGORITHM 1: MAX HEAP
// Priority: more donations first, then higher urgency
// ══════════════════════════════════════════════════════════════

struct Compare {
    bool operator()(const Patient& a, const Patient& b) {
        if (a.donations != b.donations)
            return a.donations < b.donations;
        return a.urgency < b.urgency;
    }
};

priority_queue<Patient, vector<Patient>, Compare> pq;

// ══════════════════════════════════════════════════════════════
// ALGORITHM 2: BLOOD COMPATIBILITY
// O- = universal donor (can give to any blood group)
// ══════════════════════════════════════════════════════════════

bool isCompatible(const string& donor, const string& recipient) {
    if (donor == "O-")  return true;   // universal donor
    if (donor == "O+"  && (recipient=="O+" ||recipient=="A+" ||recipient=="B+" ||recipient=="AB+")) return true;
    if (donor == "A-"  && (recipient=="A-" ||recipient=="A+" ||recipient=="AB-"||recipient=="AB+")) return true;
    if (donor == "A+"  && (recipient=="A+" ||recipient=="AB+")) return true;
    if (donor == "B-"  && (recipient=="B-" ||recipient=="B+" ||recipient=="AB-"||recipient=="AB+")) return true;
    if (donor == "B+"  && (recipient=="B+" ||recipient=="AB+")) return true;
    if (donor == "AB-" && (recipient=="AB-"||recipient=="AB+")) return true;
    if (donor == "AB+" &&  recipient=="AB+") return true;
    return false;
}

// ══════════════════════════════════════════════════════════════
// ALGORITHM 3: MERGE SORT
// Sort inventory by expiry — use oldest blood first
// ══════════════════════════════════════════════════════════════

void mergeSort(vector<Blood>& a, int l, int r) {
    if (l >= r) return;
    int m = (l + r) / 2;
    mergeSort(a, l, m);
    mergeSort(a, m + 1, r);
    vector<Blood> tmp;
    int i = l, j = m + 1;
    while (i <= m && j <= r) {
        if (a[i].expiry <= a[j].expiry) tmp.push_back(a[i++]);
        else tmp.push_back(a[j++]);
    }
    while (i <= m) tmp.push_back(a[i++]);
    while (j <= r) tmp.push_back(a[j++]);
    for (int k = 0; k < (int)tmp.size(); k++) a[l+k] = tmp[k];
}

// ══════════════════════════════════════════════════════════════
// ALGORITHM 4: BACKTRACKING — MAXIMIZE PATIENTS SERVED
//
// KEY IDEA: Instead of giving all stock to first patient,
// find the combination of patients that can be FULLY satisfied
// using available units. Partial patients are served last.
//
// Example with B- = 5 units:
//   Patients needing B-: A(5), B(3), C(2)
//   Option 1: Give 5 to A        → 1 patient FULL, 2 NONE
//   Option 2: Give 3 to B, 2 to C → 2 patients FULL, 1 NONE  ← CHOSEN (more served)
//
// The backtracking explores all combinations and picks the one
// that maximizes fully-served patients.
// ══════════════════════════════════════════════════════════════

struct BacktrackResult {
    int patientsServed;   // number of FULLY served patients
    int totalUnitsUsed;
    vector<int> assignedUnits; // units assigned to each patient
};

BacktrackResult bestResult;
vector<int> bestAssignment;

// patients    = list of patients needing same blood group (sorted by priority)
// available   = total units of this blood group available
// idx         = current patient index
// served      = patients fully served so far
// remaining   = units still available
// current     = current assignment being explored
void backtrack(
    const vector<Patient>& patients,
    int available,
    int idx,
    int served,
    int remaining,
    vector<int>& current
) {
    // Record best if this is better (more patients fully served)
    if (served > bestResult.patientsServed ||
       (served == bestResult.patientsServed &&
        (available - remaining) < bestResult.totalUnitsUsed)) {
        bestResult.patientsServed = served;
        bestResult.totalUnitsUsed = available - remaining;
        bestAssignment = current;
    }

    // Base case: processed all patients or no units left
    if (idx >= (int)patients.size() || remaining <= 0) return;

    int need = patients[idx].requiredUnits;

    // Branch 1: FULLY serve this patient (if enough units)
    if (remaining >= need) {
        current.push_back(need);
        backtrack(patients, available, idx + 1, served + 1, remaining - need, current);
        current.pop_back();
    }

    // Branch 2: SKIP this patient (give them 0 from this group)
    // They may get blood from O- later
    current.push_back(0);
    backtrack(patients, available, idx + 1, served, remaining, current);
    current.pop_back();

    // Branch 3: PARTIALLY serve (only if no full allocation possible)
    // Give whatever is left — partial is better than nothing
    if (remaining < need && remaining > 0) {
        current.push_back(remaining);
        backtrack(patients, available, idx + 1, served, 0, current);
        current.pop_back();
    }
}

// ══════════════════════════════════════════════════════════════
// MAIN ALLOCATION FUNCTION
//
// STEP 1: Group patients by blood group
// STEP 2: For each blood group, run backtracking to decide
//         who gets how many units
// STEP 3: Patients who got 0 → try O- as universal donor fallback
// STEP 4: Write results in priority order (by heap score)
// ══════════════════════════════════════════════════════════════

vector<AllocResult> allocateAll(vector<Patient>& allPatients) {
    // Map to store final allocation: patientName → units given, source
    map<string, AllocResult> resultMap;

    // Initialize all patients with NONE
    for (auto& p : allPatients) {
        resultMap[p.name] = {
            p.name, p.bloodGroup, p.requiredUnits, 0, "NONE", "NONE"
        };
    }

    // Get inventory index helper
    auto getInvIdx = [&](const string& grp) -> int {
        for (int i = 0; i < (int)inventory.size(); i++)
            if (inventory[i].group == grp) return i;
        return -1;
    };

    // ── STEP 1: Group patients by blood group ──────────────────
    // Process each blood group separately
    map<string, vector<Patient*>> byGroup;
    for (auto& p : allPatients)
        byGroup[p.bloodGroup].push_back(&p);

    // ── STEP 2: For each blood group, run backtracking ─────────
    for (auto& kv : byGroup) {
        string grp     = kv.first;
        auto&  gpats   = kv.second;  // patients needing this group

        // Sort by priority score descending (highest priority first)
        sort(gpats.begin(), gpats.end(), [](Patient* a, Patient* b) {
            return a->score > b->score;
        });

        int invIdx = getInvIdx(grp);
        int avail  = (invIdx >= 0) ? inventory[invIdx].units : 0;

        cerr << "[BT] Group " << grp << ": " << avail << " units available, "
             << gpats.size() << " patient(s) need it\n";

        if (avail <= 0) {
            cerr << "[BT] No " << grp << " available — all will try O- fallback\n";
            continue;
        }

        // Convert to value vector for backtracking
        vector<Patient> plist;
        for (auto* pp : gpats) plist.push_back(*pp);

        // Reset backtracking globals
        bestResult = {0, 0, {}};
        bestAssignment.clear();
        vector<int> cur;

        backtrack(plist, avail, 0, 0, avail, cur);

        cerr << "[BT] Best: " << bestResult.patientsServed << " patients FULL, "
             << bestResult.totalUnitsUsed << " units used\n";

        // Apply the best assignment
        int used = 0;
        for (int i = 0; i < (int)bestAssignment.size() && i < (int)plist.size(); i++) {
            int give = bestAssignment[i];
            if (give > 0) {
                resultMap[plist[i].name].given    = give;
                resultMap[plist[i].name].usedFrom = grp;
                resultMap[plist[i].name].status   =
                    (give == plist[i].requiredUnits) ? "FULL" : "PARTIAL";
                used += give;
                cerr << "[BT] " << plist[i].name << " <- " << give
                     << " units of " << grp << " ("
                     << resultMap[plist[i].name].status << ")\n";
            }
        }

        // Update inventory
        if (invIdx >= 0)
            inventory[invIdx].units = max(0, inventory[invIdx].units - used);
        cerr << "[BT] " << grp << " remaining: " << (invIdx>=0?inventory[invIdx].units:0) << "\n";
    }

    // ── STEP 3: O- fallback for patients who got nothing ───────
    int oMinusIdx = getInvIdx("O-");

    for (auto& p : allPatients) {
        auto& res = resultMap[p.name];

        // Only try O- if patient still needs blood AND is not already served
        if (res.given > 0) continue;          // already got something
        if (p.bloodGroup == "O-") continue;   // O- patients handled above

        if (oMinusIdx < 0 || inventory[oMinusIdx].units <= 0) {
            cerr << "[O-] No O- available for " << p.name << "\n";
            continue;
        }

        // Check compatibility (O- can donate to everyone)
        if (!isCompatible("O-", p.bloodGroup)) continue;

        int oAvail = inventory[oMinusIdx].units;
        int give   = min(oAvail, p.requiredUnits);

        res.given    = give;
        res.usedFrom = "O- (Universal Donor)";
        res.status   = (give == p.requiredUnits) ? "FULL" : "PARTIAL";

        inventory[oMinusIdx].units -= give;

        cerr << "[O-] " << p.name << " <- " << give
             << " units of O- (universal donor) — status: " << res.status << "\n";
        cerr << "[O-] O- remaining: " << inventory[oMinusIdx].units << "\n";
    }

    // ── STEP 4: Collect results in priority order ───────────────
    vector<AllocResult> results;
    for (auto& p : allPatients)
        results.push_back(resultMap[p.name]);

    return results;
}

// ══════════════════════════════════════════════════════════════
// FILE PATHS
// ══════════════════════════════════════════════════════════════

string INV_PATH  = "inventory.txt";
string INP_PATH  = "input.txt";
string OUT_PATH  = "output.txt";
string INV_AFTER = "inventory_after.txt";

// ══════════════════════════════════════════════════════════════
// LOAD / WRITE FILES
// ══════════════════════════════════════════════════════════════

void loadInventory() {
    ifstream f(INV_PATH.c_str());
    if (!f.is_open()) { cerr << "[ERROR] Cannot open: " << INV_PATH << "\n"; return; }
    Blood b;
    while (f >> b.group >> b.units >> b.expiry)
        inventory.push_back(b);
    f.close();
    cerr << "[C++] Inventory loaded (" << inventory.size() << " groups):\n";
    for (auto& x : inventory)
        cerr << "        " << x.group << " = " << x.units << " units\n";
    if (!inventory.empty())
        mergeSort(inventory, 0, (int)inventory.size() - 1);
}

vector<Patient> loadPatients() {
    ifstream f(INP_PATH.c_str());
    if (!f.is_open()) { cerr << "[ERROR] Cannot open: " << INP_PATH << "\n"; return {}; }
    Patient p;
    vector<Patient> list;
    while (f >> p.name >> p.bloodGroup >> p.urgency >> p.requiredUnits >> p.donations) {
        p.score = p.donations * 10 + p.urgency;
        pq.push(p);
        list.push_back(p);
        cerr << "[C++] Patient: " << p.name << " | " << p.bloodGroup
             << " | need=" << p.requiredUnits << " | score=" << p.score << "\n";
    }
    f.close();
    cerr << "[C++] Total patients: " << list.size() << "\n";
    return list;
}

void writeOutput(const vector<AllocResult>& results) {
    ofstream out(OUT_PATH.c_str());
    if (!out.is_open()) { cerr << "[ERROR] Cannot write: " << OUT_PATH << "\n"; return; }
    out << "Name | Blood | Given | Status\n";
    out << "-----------------------------\n";
    for (auto& r : results) {
        out << r.name << " | " << r.bloodGroup << " | " << r.given << " | " << r.status << "\n";
        cerr << "[OUT] " << r.name << " | " << r.bloodGroup << " | "
             << r.given << "/" << r.required << " | " << r.status
             << " (from: " << r.usedFrom << ")\n";
    }
    out.close();
    cerr << "[C++] output.txt written\n";
}

void writeUpdatedInventory() {
    ofstream f(INV_AFTER.c_str());
    if (!f.is_open()) { cerr << "[ERROR] Cannot write: " << INV_AFTER << "\n"; return; }
    for (auto& b : inventory)
        f << b.group << " " << b.units << " " << b.expiry << "\n";
    f.close();
    cerr << "[C++] inventory_after.txt written\n";
    cerr << "[C++] Final inventory:\n";
    for (auto& b : inventory)
        cerr << "        " << b.group << " = " << b.units << " units\n";
}

// ══════════════════════════════════════════════════════════════
// MAIN
// ══════════════════════════════════════════════════════════════

int main(int argc, char* argv[]) {
    if (argc >= 4) {
        INV_PATH = argv[1];
        INP_PATH = argv[2];
        OUT_PATH = argv[3];
        string dir = OUT_PATH;
        size_t pos = dir.find_last_of("/\\");
        INV_AFTER  = (pos != string::npos)
            ? dir.substr(0, pos + 1) + "inventory_after.txt"
            : "inventory_after.txt";
    }

    cerr << "[C++] inventory      : " << INV_PATH  << "\n";
    cerr << "[C++] input          : " << INP_PATH  << "\n";
    cerr << "[C++] output         : " << OUT_PATH  << "\n";
    cerr << "[C++] inventory_after: " << INV_AFTER << "\n";

    loadInventory();
    vector<Patient> patients = loadPatients();

    if (patients.empty()) {
        cerr << "[C++] No patients to process\n";
        ofstream out(OUT_PATH.c_str());
        out << "Name | Blood | Given | Status\n";
        out << "-----------------------------\n";
        out.close();
        writeUpdatedInventory();
        return 0;
    }

    // Sort patients by score descending (same as heap order)
    sort(patients.begin(), patients.end(), [](const Patient& a, const Patient& b) {
        return a.score > b.score;
    });

    vector<AllocResult> results = allocateAll(patients);

    writeOutput(results);
    writeUpdatedInventory();

    cerr << "[C++] Done!\n";
    return 0;
}