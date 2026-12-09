#ifndef CLOUD_FOLDER_H_
#define CLOUD_FOLDER_H_

// Cloud saves on this Vita: a save folder per online username in save-cloud, its sync state, backups and kept copies.
// No network or crypto.

#include "vault_zip.h"
#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace cloud {

using pf::vaultzip::Bytes;
using pf::vaultzip::Entry;

const char RootName[] = "save-cloud";
const char Profiles[] = "NFS Underground 2";     // what the game makes in its save folder (C:\save)
const char StateName[] = "cloud_sync.txt";
const char SessionName[] = "session.txt";       // in save-cloud: the folder the launcher chose for this run
const char BackupsName[] = "backups";           // the last BackupsKept folders a download replaced
const char KeptName[] = "kept";                 // both sides of a conflict, never deleted
const int BackupsKept = 5;
const char CfgKey[] = "cloud_saves";

// A username as a folder name; empty when nothing is left.
std::string folderName(const std::string& name);
// <game>/save-cloud/<folderName>; empty without a folder name.
std::string userFolder(const std::string& gameFolder, const std::string& name);

struct Session
{
    std::string folder;     // folderName of the user
    std::string name;       // the username, for the log
};
bool writeSession(const std::string& gameFolder, const Session& session);
bool readSession(const std::string& gameFolder, Session* session);
void removeSession(const std::string& gameFolder);

// What the folder last matched in the cloud; never a secret.
struct State
{
    std::string box;            // fingerprint of the vault the folder follows; empty: none yet
    std::string rev;            // the cloud's version (ETag) the folder matched last
    std::string hash;           // hashOf the folder's files then
    bool pending = false;       // a save since then that has not gone up
    std::string pendingAfter;   // the rev that save followed
};
State readState(const std::string& folder);
bool writeState(const std::string& folder, const State& state);
// After a save: pending, following the state's rev.
bool markPending(const std::string& folder);

struct Local
{
    std::vector<Entry> files;   // path from the folder, forward slashes, in path order
    uint64_t bytes = 0;
    std::string hash;
};
// Whether a cloud save carries the path (profiles, not covers).
bool kept(const std::string& path);
Local readLocal(const std::string& folder);
std::string hashOf(const std::vector<Entry>& files);
std::string shortHash(const std::string& hash);

// Zips files to <folder>/<sub>/<prefix>-<time>.zip; returns its path.
std::string keepZip(const std::string& folder, const char* sub, const char* prefix, const std::vector<Entry>& files,
                    int keepLast);
// Theirs replace the folder's files; files theirs lack go.
bool restore(const std::string& folder, const std::vector<Entry>& theirs, const Local& local);

bool writeFile(const std::string& path, const Bytes& data);
void makeFolders(const std::string& path);

}}

#endif
