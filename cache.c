#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hashtable.h"
#include "cache.h"

// Forward declarations for doubly-linked list functions
void dllist_insert_head(struct cache *cache, struct cache_entry *ce);
void dllist_move_to_head(struct cache *cache, struct cache_entry *ce);
struct cache_entry *dllist_remove_tail(struct cache *cache);

/**
 * Allocate a cache entry
 */
struct cache_entry *alloc_entry(char *path, char *content_type, void *content, int content_length)
{
    struct cache_entry *entry = malloc(sizeof(struct cache_entry));
    if (entry == NULL) {
        return NULL;
    }
    
    entry->path = malloc(strlen(path) + 1);
    entry->content_type = malloc(strlen(content_type) + 1);
    entry->content = malloc(content_length);
    
    if (entry->path == NULL || entry->content_type == NULL || entry->content == NULL) {
        free(entry->path);
        free(entry->content_type);
        free(entry->content);
        free(entry);
        return NULL;
    }
    
    strcpy(entry->path, path);
    strcpy(entry->content_type, content_type);
    memcpy(entry->content, content, content_length);
    entry->content_length = content_length;
    entry->prev = NULL;
    entry->next = NULL;
    
    return entry;
}

/**
 * Deallocate a cache entry
 */
void free_entry(struct cache_entry *entry)
{
    if (entry == NULL) return;
    
    free(entry->path);
    free(entry->content_type);
    free(entry->content);
    free(entry);
}

/**
 * Insert a cache entry at the head of the linked list
 */
void dllist_insert_head(struct cache *cache, struct cache_entry *ce)
{
    // Insert at the head of the list
    if (cache->head == NULL) {
        cache->head = cache->tail = ce;
        ce->prev = ce->next = NULL;
    } else {
        cache->head->prev = ce;
        ce->next = cache->head;
        ce->prev = NULL;
        cache->head = ce;
    }
}

/**
 * Move a cache entry to the head of the list
 */
void dllist_move_to_head(struct cache *cache, struct cache_entry *ce)
{
    if (ce != cache->head) {
        if (ce == cache->tail) {
            // We're the tail
            cache->tail = ce->prev;
            cache->tail->next = NULL;
        } else {
            // We're neither the head nor the tail
            ce->prev->next = ce->next;
            ce->next->prev = ce->prev;
        }
        
        ce->next = cache->head;
        cache->head->prev = ce;
        ce->prev = NULL;
        cache->head = ce;
    }
}

/**
 * Removes the tail from the list and returns it
 * 
 * NOTE: does not deallocate the tail
 */
struct cache_entry *dllist_remove_tail(struct cache *cache)
{
    if (cache->tail == NULL) {
        return NULL;
    }
    
    struct cache_entry *oldtail = cache->tail;
    
    if (cache->tail->prev != NULL) {
        cache->tail = oldtail->prev;
        cache->tail->next = NULL;
    } else {
        // Only one element in the list
        cache->head = cache->tail = NULL;
    }
    
    oldtail->prev = oldtail->next = NULL;
    cache->cur_size--;
    
    return oldtail;
}

/**
 * Create a new cache
 * 
 * max_size: maximum number of entries in the cache
 * hashsize: hashtable size (0 for default)
 */
struct cache *cache_create(int max_size, int hashsize)
{
    struct cache *cache = malloc(sizeof(struct cache));
    if (cache == NULL) {
        return NULL;
    }
    
    cache->index = hashtable_create(hashsize, NULL);
    if (cache->index == NULL) {
        free(cache);
        return NULL;
    }
    
    cache->head = NULL;
    cache->tail = NULL;
    cache->max_size = max_size;
    cache->cur_size = 0;
    
    return cache;
}

/**
 * LRU Cache implementation
 * Store an entry in the cache
 *
 * This will also remove the least-recently-used items as necessary.
 * 
 * NOTE: doesn't check for duplicate cache entries
 */
void cache_put(struct cache *cache, char *path, char *content_type, void *content, int content_length)
{
    // Check if entry already exists
    struct cache_entry *existing = hashtable_get(cache->index, path);
    
    if (existing != NULL) {
        // Update existing entry
        free(existing->content_type);
        free(existing->content);
        
        existing->content_type = malloc(strlen(content_type) + 1);
        existing->content = malloc(content_length);
        
        if (existing->content_type && existing->content) {
            strcpy(existing->content_type, content_type);
            memcpy(existing->content, content, content_length);
            existing->content_length = content_length;
            
            // Move to head
            dllist_move_to_head(cache, existing);
        }
        return;
    }
    
    // Create new entry
    struct cache_entry *new_entry = alloc_entry(path, content_type, content, content_length);
    if (new_entry == NULL) {
        return;
    }
    
    // If cache is full, remove tail
    while (cache->cur_size >= cache->max_size) {
        struct cache_entry *old_tail = dllist_remove_tail(cache);
        if (old_tail) {
            hashtable_delete(cache->index, old_tail->path);
            free_entry(old_tail);
        }
    }
    
    // Insert at head
    dllist_insert_head(cache, new_entry);
    hashtable_put(cache->index, path, new_entry);
    cache->cur_size++;
}

/**
 * Retrieve an entry from the cache
 */
struct cache_entry *cache_get(struct cache *cache, char *path)
{
    struct cache_entry *entry = hashtable_get(cache->index, path);
    
    if (entry != NULL) {
        // Move to head (most recently used)
        dllist_move_to_head(cache, entry);
    }
    
    return entry;
}