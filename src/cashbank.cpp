// Kerosene - Player > Cash & Bank, laid out like Menyoo's page: live balances, add / remove by account, deposits.
// All the changing goes through wallet.cpp (the game's own inventory code, build 1.0.2.1). Accounts, named as the game names them:
//   Pocket Cash        the wallet bucket (the game caps it at $20,000)
//   BuckMe Checking    the game's bank balance (every stack of the bank bucket): the number on the HUD and in the BuckMe app
//   Family Savings     the savings goal in the BuckMe app: shown only (it is not in the bank bucket; see findSavings)
//   Safe / Stash Bag   the stash bucket
#include "kerosene.h"
#include <algorithm>
#include <cctype>

namespace cashbank {
namespace {

enum Account { Pocket = 0, Checking = 1, Stash = 2, AccountCount };
const char* kAccountName[AccountCount] = {"Pocket Cash", "BuckMe Checking", "Safe / Stash Bag"};
const wallet::Bucket kBucket[AccountCount] = {wallet::Bucket::Wallet, wallet::Bucket::Bank, wallet::Bucket::Stash};
int g_account = Pocket;

std::string money(int64_t v) {
    std::string d = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0) out += ',';
        out += d[i];
    }
    return (v < 0 ? "-$" : "$") + out;
}

struct Balances { bool ok = false; int64_t pocket = 0, checking = 0, stash = 0, total = 0, family = -1; };
Balances g_bal;
double g_nextRead = 0;
uint32_t g_familyHash = 0;  // the currency container found to hold Family Savings (findSavings), 0 = not found yet

uint32_t joaat(const std::string& s) {
    uint32_t h = 0;
    for (char c : s) { h += uint32_t((c >= 'A' && c <= 'Z') ? c + 32 : c); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

int64_t sumOf(const std::vector<int64_t>& v) {
    int64_t t = 0;
    for (int64_t q : v) if (q > 0) t += q;
    return t;
}

const Balances& balances(bool force = false) {
    const double t = util::now();
    if (!force && t < g_nextRead) return g_bal;
    g_nextRead = t + 0.5;
    int64_t all[4] = {};
    Balances b;
    if (wallet::balances(all) == wallet::Result::Ok) {
        b.ok = true;
        b.pocket = all[0]; b.checking = all[1]; b.stash = all[2]; b.total = all[3];
        std::vector<int64_t> st;
        if (g_familyHash && wallet::probe(g_familyHash, &st) == wallet::Result::Ok) b.family = sumOf(st);
    }
    g_bal = b;
    return g_bal;
}

int64_t cap(Account a) { return a == Pocket ? wallet::kWalletCap : a == Checking ? wallet::kBuckMeCap : wallet::kBuckMeCap; }

int64_t current(Account a) {
    const Balances& b = balances(true);
    return a == Pocket ? b.pocket : a == Checking ? b.checking : b.stash;
}

void report(Account a, wallet::Result r, int64_t before, int64_t after, const char* what) {
    if (r == wallet::Result::Ok) {
        util::notify("%s: %s %s -> %s", kAccountName[a], what, money(before).c_str(), money(after).c_str());
        if (a == Pocket) util::notify("The game's cash display catches up after your next purchase or shop visit");
    } else if (r == wallet::Result::AtLimit) {
        util::notify("%s is already full (%s)", kAccountName[a], money(cap(a)).c_str());
    } else {
        util::notify("%s not changed: %s", kAccountName[a], wallet::text(r));
    }
    balances(true);
}

void addTo(Account a, int64_t amount) {
    int64_t before = 0, after = 0;
    const wallet::Result r = wallet::add(amount, &before, &after, kBucket[a]);
    report(a, r, before, after, "added");
    if (r == wallet::Result::Ok && after < before + amount) util::notify("%s holds at most %s here", kAccountName[a], money(cap(a)).c_str());
}

void removeFrom(Account a, int64_t amount) {
    const int64_t now = current(a);
    if (now <= 0) return util::notify("%s is empty", kAccountName[a]);
    const int64_t target = std::max<int64_t>(1, now - amount);  // the game removes an emptied cash item, so one dollar stays
    int64_t before = 0, after = 0;
    report(a, wallet::set(target, &before, &after, kBucket[a]), before, after, "removed");
}

void setTo(Account a, int64_t value) {
    int64_t before = 0, after = 0;
    report(a, wallet::set(std::max<int64_t>(1, std::min(value, cap(a))), &before, &after, kBucket[a]), before, after, "set");
}

bool parseMoney(const std::string& s, int64_t* out) {
    int64_t v = 0;
    bool any = false;
    for (char c : s) {
        if (std::isdigit((unsigned char)c)) { any = true; v = v * 10 + (c - '0'); if (v > 100000000000LL) return false; }
        else if (c == '$' || c == ',' || c == ' ' || c == '.') { if (c == '.') break; }
        else return false;
    }
    *out = v;
    return any;
}

void askAmount(const char* prompt, std::function<void(int64_t)> done) {
    ui::textInput(prompt, "", [done](const std::string& s) {
        int64_t v = 0;
        if (!parseMoney(s, &v) || v <= 0) return util::notify("Type a whole dollar amount, like 25000");
        done(v);
    });
}

void repairCaps() {
    const Balances& b = balances(true);
    if (!b.ok) return util::notify("Can't read the balances: %s", "the game's wallet code isn't available");
    bool did = false;
    if (b.pocket > wallet::kWalletCap) {
        int64_t before = 0, after = 0;
        const wallet::Result r = wallet::set(wallet::kWalletCap, &before, &after, wallet::Bucket::Wallet);
        util::notify("Pocket Cash %s -> %s (%s)", money(before).c_str(), money(after).c_str(), wallet::text(r));
        did = true;
    }
    if (b.checking > wallet::kBuckMeCap) {
        int64_t before = 0, after = 0;
        const wallet::Result r = wallet::set(wallet::kBuckMeCap, &before, &after, wallet::Bucket::Bank);
        util::notify("BuckMe Checking %s -> %s (%s)", money(before).c_str(), money(after).c_str(), wallet::text(r));
        did = true;
    }
    if (!did) util::notify("Nothing overflowed: pocket cash %s of %s", money(b.pocket).c_str(), money(wallet::kWalletCap).c_str());
    balances(true);
}

// Diagnostic: lists the stacks of the three known containers and tries a list of likely names for the others, to find where
// the BuckMe app's Family Savings lives. Everything goes to ViceHook.log ("cash stacks:" lines); nothing is written.
void findSavings() {
    if (!wallet::supported()) return util::notify("Not available on this game build");
    const struct { const char* name; uint32_t hash; } known[] = {
        {"PATHSET_PLAYER_CURRENCY", 0x96F2DE61u}, {"PATHSET_PLAYER_CURRENCY_BANK", 0x545AA73Au}, {"PATHSET_PLAYER_CURRENCY_STASH", 0xA1768710u}};
    std::vector<int64_t> st;
    for (const auto& k : known) {
        const wallet::Result r = wallet::probe(k.hash, &st);
        std::string list;
        for (size_t i = 0; i < st.size(); ++i) list += (i ? "," : "") + std::to_string(st[i]);
        util::log("cash stacks: %s %08X: %s [%s]", k.name, k.hash, wallet::text(r), list.c_str());
    }
    static const char* kSuffix[] = {"SAVINGS", "FAMILY_SAVINGS", "SAVINGS_FAMILY", "PHONE_SAVINGS", "SAVINGS_GOAL", "GOAL", "FAMILY", "VAULT",
        "SAFE", "CHECKING", "BUCKME", "BUCKME_SAVINGS", "BUCKME_CHECKING", "SAVINGS_ACCOUNT", "SAVE", "SAVED", "JOINT", "JOINT_SAVINGS", "SHARED",
        "SHARED_SAVINGS", "HOME", "HOUSE", "NEST_EGG", "RAINY_DAY", "EMERGENCY", "TRUST", "INVEST", "INVESTMENT", "STASH_BAG", "SAFE_BOX",
        "DEPOSIT", "ESCROW", "BANK_SAVINGS", "BANK_2", "BANK_CHECKING", "SPLIT", "REWARD", "REWARDS", "PERKS", "BANK_SAVINGS_FAMILY", "FAMILY_BANK", "SAVINGS_1", "SAVINGS_2"};
    static const char* kPrefix[] = {"PATHSET_PLAYER_CURRENCY_", "PATHSET_PLAYER_"};
    int found = 0, tried = 0;
    uint32_t pick = 0;
    for (const char* pre : kPrefix)
        for (const char* suf : kSuffix) {
            const std::string name = std::string(pre) + suf;
            const uint32_t h = joaat(name);
            ++tried;
            const wallet::Result r = wallet::probe(h, &st);
            if (r == wallet::Result::Invalid || r == wallet::Result::NotReady) continue;
            ++found;
            std::string list;
            for (size_t i = 0; i < st.size(); ++i) list += (i ? "," : "") + std::to_string(st[i]);
            util::log("cash stacks: FOUND %s %08X: %s [%s]", name.c_str(), h, wallet::text(r), list.c_str());
            if (r == wallet::Result::Ok && (!pick || sumOf(st) == 100000)) pick = h;
        }
    if (pick) g_familyHash = pick;
    balances(true);
    util::notify("Searched %d names: %d containers found (see ViceHook.log, lines starting 'cash stacks')", tried, found);
}

const int64_t kAdd[] = {1000, 10000, 100000, 1000000, 10000000};
const int64_t kDeposit[] = {100000, 1000000};

void section(ui::Menu& m, const char* title) {
    m.info(std::string("--  ") + title + "  --", "", [] { return std::string(); });
}

void build(ui::Menu& m) {
    std::string why;
    const bool ok = wallet::supported(&why);
    const std::string note = ok ? " Works through the game's inventory code on game build 1.0.2.1 only. The game's own cash display "
                                  "catches up after your next purchase or shop visit."
                                : " Not available: " + why + ".";
    section(m, "LIVE STORY MODE BALANCES");
    m.info("Pocket Cash", "Cash in your wallet. The game holds at most $20,000 here.", [] { const auto& b = balances(); return b.ok ? money(b.pocket) : std::string("n/a"); }).exp();
    m.info("BuckMe Checking", "Your BuckMe checking account: the number on the HUD and at the top of the BuckMe app.", [] { const auto& b = balances(); return b.ok ? money(b.checking) : std::string("n/a"); }).exp();
    m.info("Family Savings", "The savings goal in the BuckMe app. Shown only: it can't be added to or removed here.", [] {
        const auto& b = balances();
        return !b.ok ? std::string("n/a") : b.family >= 0 ? money(b.family) : std::string("not found");
    }).exp();
    m.info("Safe / Stash Bag", "Cash kept in the safe or stash bag.", [] { const auto& b = balances(); return b.ok ? money(b.stash) : std::string("n/a"); }).exp();
    m.info("Total Net Cash", "The game's own total (pocket cash, BuckMe checking and the stash).", [] { const auto& b = balances(); return b.ok ? money(b.total) : std::string("n/a"); }).exp();
    m.action("Refresh Live Balances", "Reads the balances again now.", [] { balances(true); util::notify("Balances refreshed"); });
    m.action("Repair Overflowed Cash Caps", "If an account holds more than the game allows (pocket cash over $20,000 makes shops reject your purchases), "
             "brings it back down to the limit.", [] { repairCaps(); });
    if (ok) m.exp(); else m.na();
    m.action("Find Family Savings (Diagnostic)", "Looks for where the BuckMe app's Family Savings is kept and writes what it finds to ViceHook.log "
             "(lines starting 'cash stacks'). Reads only, changes nothing.", [] { findSavings(); });
    if (ok) m.exp(); else m.na();

    section(m, "ADD STORY MODE CASH (LIVE)");
    m.list("Cash Account", &g_account, {kAccountName[0], kAccountName[1], kAccountName[2]},
           "Which account the add and remove rows below change.", [] { ui::refresh(); });
    const Account a = Account(g_account);
    for (int64_t v : kAdd) {
        m.action("Add " + money(v) + " (" + kAccountName[a] + ")", "Adds " + money(v) + " to " + kAccountName[a] + "." + note,
                 [v] { addTo(Account(g_account), v); });
        if (ok) m.exp(); else m.na();
    }
    m.action("Set Exact Cash... (" + std::string(kAccountName[a]) + ")", "Type the amount " + std::string(kAccountName[a]) + " should hold." + note,
             [] { askAmount("Set the account to (whole dollars):", [](int64_t v) { setTo(Account(g_account), v); }); });
    if (ok) m.exp(); else m.na();

    section(m, "REMOVE STORY MODE CASH (LIVE)");
    for (int64_t v : kAdd) {
        m.action("Remove " + money(v) + " (" + kAccountName[a] + ")", "Takes " + money(v) + " out of " + kAccountName[a] + "; one dollar always stays (the game removes an empty cash item)." + note,
                 [v] { removeFrom(Account(g_account), v); });
        if (ok) m.exp(); else m.na();
    }
    m.action("Remove Custom Cash... (" + std::string(kAccountName[a]) + ")", "Type an amount to take out." + note,
             [] { askAmount("Remove (whole dollars):", [](int64_t v) { removeFrom(Account(g_account), v); }); });
    if (ok) m.exp(); else m.na();
    m.action("Zero Out Account (" + std::string(kAccountName[a]) + ")", "Takes everything out except one dollar (the game removes an empty cash item)." + note,
             [] { setTo(Account(g_account), 1); });
    if (ok) m.exp(); else m.na();

    section(m, "DIRECT SAFE / STASH SHORTCUTS");
    for (int64_t v : kDeposit) {
        m.action("Deposit " + money(v) + " to Safe / Stash Bag", "Adds " + money(v) + " to the safe / stash bag." + note,
                 [v] { addTo(Stash, v); });
        if (ok) m.exp(); else m.na();
    }
}

}  // namespace

void fill(int menuId) {
    ui::get(menuId).rebuild = [](ui::Menu& m) {
        m.items.clear();
        build(m);
    };
}

}  // namespace cashbank
