// -*- mode: c++; c-basic-offset:4 -*-

// This file is part of libdap, A C++ implementation of the OPeNDAP Data
// Access Protocol.

// Copyright (c) 2008 OPeNDAP, Inc.
// Author: James Gallagher <jgallagher@opendap.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
//
// You can contact OPeNDAP, Inc. at PO Box 112, Saunderstown, RI. 02874-0112.

#ifndef _http_cache_table_h
#define _http_cache_table_h

#include <cstdio>
#include <ctime>
#include <map>
#include <string>
#include <vector>

// These are defined in HTTPCache.cc. jhrg 2/21/23
extern const std::string CACHE_META;
extern const std::string CACHE_INDEX;
extern const std::string CACHE_EMPTY_ETAG;

#define NO_LM_EXPIRATION (24 * 3600)  // 24 hours
#define MAX_LM_EXPIRATION (48 * 3600) // Max expiration from LM

// If using LM to find the expiration then take 10% and no more than
// MAX_LM_EXPIRATION.
#ifndef LM_EXPIRATION
#define LM_EXPIRATION(t) (min((MAX_LM_EXPIRATION), static_cast<int>((t) / 10)))
#endif

namespace libdap {

int get_hash(const std::string &url);

/** The table of entries in the client-side cache. This class maintains a table
 of CacheEntries, where one instance of CacheEntry is made for
 each item in the cache.

 @note Thread safety: this class and its CacheEntry objects have no locks of
 their own. Every call into them must be made while holding
 HTTPCache::d_cache_mutex. HTTPCache's public methods all do that.

 Entry lifecycle (FR-007, FR-008, FR-009):
 - A reader that gets a response body 'pins' its entry
   (get_pinned_entry() + bind_entry_to_data()) until it releases the body
   (uncouple_entry_from_data()). Any thread may release it.
 - A pinned entry is never deleted and its body file is never changed. GC
   skips it, and HTTPCache::purge_cache() refuses to run.
 - Releasing an entry never deletes it; it stays until GC or a purge removes
   it. The one exception is a 'detached' entry, below.
 - Replacing a pinned entry (remove_entry_from_cache_table()) doesn't wait:
   the entry is taken out of the table and 'detached', and its files are
   removed when its last reader releases it. The replacement uses a new file. */
class HTTPCacheTable {
public:
    /** A struct used to store information about responses in the
     cache's volatile memory.

     About pinning: \c readers counts the clients that hold an open body for
     this entry. The HTTPCacheTable object keeps a map that binds each FILE*
     returned to a client to its entry, so the client can say it is done with
     <code>FILE *response</code> and the table can unpin the entry. All access
     requires HTTPCache::d_cache_mutex (see HTTPCacheTable). */
    struct CacheEntry {
    private:
        std::string url; // Location
        int hash = -1;
        int hits = 0; // Hit counts
        std::string cachename;

        std::string etag;
        time_t lm = -1; // Last modified
        time_t expires = -1;
        time_t date = -1; // From the response header.
        time_t age = -1;
        time_t max_age = -1; // From Cache-Control

        unsigned long size = 0; // Size of cached entity body
        bool range = false;     // Range is not currently supported. 10/02/02 jhrg

        time_t freshness_lifetime = 0;
        time_t response_time = 0;
        time_t corrected_initial_age = 0;

        bool must_revalidate = false;
        bool no_cache = false; // This field is not saved in the index.

        int readers = 0;       // Number of clients with an open body for this entry.
        bool detached = false; // Replaced while pinned; no longer in the table.

        /// Record one more reader.
        void pin() { ++readers; }

        /// Record that a reader is done. @exception InternalErr if no reader holds the entry.
        void unpin();

        // Allow HTTPCacheTable methods access and the test class, too
        friend class HTTPCacheTable;
        friend class HTTPCacheTest;

        // Allow access by the functors used in HTTPCacheTable
        friend class WriteOneCacheEntry;

    public:
        /** @brief Returns cache filename for this entry. */
        std::string get_cachename() const { return cachename; }

        /** @brief Returns response ETag value. */
        std::string get_etag() const { return etag; }

        /** @brief Returns `Last-Modified` timestamp. */
        time_t get_lm() const { return lm; }

        /** @brief Returns `Expires` timestamp. */
        time_t get_expires() const { return expires; }

        /** @brief Returns parsed `Cache-Control: max-age` value. */
        time_t get_max_age() const { return max_age; }

        /** @brief Sets cached response body size in bytes. @param sz Body size in bytes. */
        void set_size(unsigned long sz) { size = sz; }

        /** @brief Returns computed freshness lifetime. */
        time_t get_freshness_lifetime() const { return freshness_lifetime; }

        /** @brief Returns response-time timestamp used for age calculations. */
        time_t get_response_time() const { return response_time; }

        /** @brief Returns corrected initial age value. */
        time_t get_corrected_initial_age() const { return corrected_initial_age; }

        /** @brief Returns `must-revalidate` directive state. */
        bool get_must_revalidate() const { return must_revalidate; }

        /** @brief Sets `no-cache` directive state. @param state New state. */
        void set_no_cache(bool state) { no_cache = state; }

        /** @brief Returns `no-cache` directive state. */
        bool is_no_cache() const { return no_cache; }

        /** @brief Returns true while at least one reader holds this entry's body. */
        bool is_pinned() const { return readers > 0; }

        CacheEntry() = default;

        /** @brief Builds an entry with URL and computed hash. @param u Cached resource URL. */
        explicit CacheEntry(std::string u) : url(std::move(u)) { hash = get_hash(url); }
    }; // CacheEntry

    // Typedefs for CacheTable. A CacheTable is a vector of vectors of
    // CacheEntries. The outer vector is accessed using the hash value.
    // Entries with matching hashes occupy successive positions in the inner
    // vector (that's how hash collisions are resolved). Search the inner
    // vector for a specific match.

    /** @brief Bucket of cache-entry pointers for one hash slot. */
    using CacheEntries = std::vector<CacheEntry *>;
    /** @brief Full hash table of cache-entry buckets. */
    using CacheTable = std::vector<CacheEntries>;

    friend class HTTPCacheTest;

private:
    CacheTable d_cache_table;

    std::string d_cache_root;
    unsigned int d_block_size; // File block size.
    unsigned long d_current_size = 0;

    std::string d_cache_index;
    int d_new_entries = 0;

    // Open response bodies and the (pinned) entries they belong to.
    std::map<FILE *, HTTPCacheTable::CacheEntry *> d_locked_entries;

    // Entries replaced while pinned. They're out of d_cache_table, and are
    // deleted (with their files) when their last reader releases them.
    std::vector<CacheEntry *> d_detached;

    CacheEntry *find_entry(int hash, const std::string &url);
    CacheEntry *get_pinned_entry(int hash, const std::string &url);
    bool cache_index_delete();
    bool cache_index_read();
    CacheEntry *cache_index_parse_line(const char *line);
    std::string create_hash_directory(int hash);
    void remove_cache_entry(const HTTPCacheTable::CacheEntry *entry);
    void delete_detached_entries();

public:
    /**
     * @brief Builds a cache table rooted at `cache_root`.
     * @param cache_root Cache root directory.
     * @param block_size Filesystem block size used for accounting.
     */
    HTTPCacheTable(const std::string &cache_root, int block_size);
    HTTPCacheTable(const HTTPCacheTable &) = delete;
    HTTPCacheTable &operator=(const HTTPCacheTable &) = delete;
    HTTPCacheTable() = delete;

    virtual ~HTTPCacheTable();

    //@{ @name Accessors/Mutators
    unsigned long get_current_size() const { return d_current_size; }

    void set_current_size(unsigned long sz) { d_current_size = sz; }

    unsigned int get_block_size() const { return d_block_size; }

    void set_block_size(unsigned int sz) { d_block_size = sz; }

    int get_new_entries() const { return d_new_entries; }

    void increment_new_entries() { ++d_new_entries; }

    std::string get_cache_root() const { return d_cache_root; }

    void set_cache_root(const std::string &cr) { d_cache_root = cr; }
    //@}

    void delete_expired_entries(time_t time = 0);
    void delete_by_hits(int hits);
    void delete_by_size(unsigned long size);
    void delete_all_entries();

    void create_location(CacheEntry *entry);
    void add_entry_to_cache_table(CacheEntry *entry);
    void cache_index_write();
    void remove_entry_from_cache_table(const std::string &url);

    /**
     * @brief Looks up the entry for \c url without pinning it.
     * @param url Look for this URL.
     * @return The entry, owned by the table, or nullptr. Valid only while the
     * caller holds HTTPCache::d_cache_mutex.
     */
    CacheEntry *find_entry(const std::string &url);

    /**
     * @brief Looks up the entry for \c url and pins it.
     * @param url Look for this URL.
     * @return The pinned entry, owned by the table, or nullptr. The caller must
     * either bind it to a body with bind_entry_to_data() (and later release
     * it with uncouple_entry_from_data()) or call unpin_entry().
     */
    CacheEntry *get_pinned_entry(const std::string &url);

    /**
     * @brief Undoes get_pinned_entry() for an entry that was never bound to a body.
     * @param entry A pinned entry.
     * @exception InternalErr if \c entry is not pinned.
     */
    void unpin_entry(CacheEntry *entry);

    void calculate_time(HTTPCacheTable::CacheEntry *entry, int default_expiration, time_t request_time);
    void parse_headers(HTTPCacheTable::CacheEntry *entry, unsigned long max_entry_size,
                       const std::vector<std::string> &headers);

    // These should move back to HTTPCache
    /**
     * @brief Records that \c body is an open response for the pinned \c entry, and counts a hit.
     * @param entry Pinned cache entry that owns the response body.
     * @param body Open response stream.
     */
    void bind_entry_to_data(CacheEntry *entry, FILE *body);
    /**
     * @brief Releases the reader that holds \c body and unpins its entry.
     *
     * The entry stays in the cache unless it was detached (replaced while
     * pinned) and this was its last reader; then its files and the entry are removed.
     * @param body Open response stream previously bound to an entry. Not closed here.
     * @exception InternalErr if \c body is not bound to an entry (e.g. released twice).
     */
    void uncouple_entry_from_data(FILE *body);

    /** @brief Returns true if any responses are currently in use (pinned). */
    bool is_locked_read_responses() const;
};

} // namespace libdap
#endif
