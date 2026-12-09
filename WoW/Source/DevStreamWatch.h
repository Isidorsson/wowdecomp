#ifndef WOW_SOURCE_DEVSTREAMWATCH_H
#define WOW_SOURCE_DEVSTREAMWATCH_H

#include <string>
#include <vector>

// Dev stream only: folders watched for changes on threads of their own. Changes are collected here and taken on the
// main thread; nothing in this file touches the client.
struct DevStreamChange {
    std::string root;      // the watched folder, absolute, with a trailing backslash
    std::string relative;  // the file under it, backslashed; empty when the watch lost track and the root needs a rescan
    bool removed;
};

// Starts watching root once; later calls with the same root (any case) do nothing. Returns false if it can't be opened.
bool DevStreamWatchAdd(const std::string& root, bool recursive);

// Moves every change collected since the last call into out.
void DevStreamWatchTake(std::vector<DevStreamChange>& out);

#endif
