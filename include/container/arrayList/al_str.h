/*
 * al_str.h - Dynamic array list of Str* for the C Libraries Framework
 *
 * Features:
 *   - Dynamic, growable array of Str pointers
 *   - Arena or heap allocation support
 *   - Add, remove, access, and manage Str* elements efficiently
 *
 * Usage Example:
 *   @code
 *   AL_Str list = al_str_init_1();
 *   al_str_add_last(&list, &some_str);
 *   Str *str = al_str_at(&list, 0);
 *   al_str_uninit(&list);
 *   @endcode
 *
 * Error Handling:
 *   All functions check for null pointers and invalid arguments. If invalid, the function returns early and logs an error.
 *
 * Thread Safety:
 *   Not thread-safe. Caller must synchronize if used from multiple threads.
 *
 * See al_str.c for implementation details.
 */

#ifndef CONTAINER_ARRAYLINKEDLIST_STR_H
#define CONTAINER_ARRAYLINKEDLIST_STR_H

#include <container/str/str.h>

/**
 * @brief Dynamic array list of Str pointers.
 */
typedef struct {
#ifdef ARENA_IMPLEMENTATION
    Arena   *allocator; /**< Arena allocator pointer (if used) */
#endif // ARENA_IMPLEMENTATION
    USize   capacity;   /**< Allocated capacity */
    Str* data;       /**< Array of Str pointers */
    USize   size;       /**< Number of elements */
} AL_Str;

#ifdef ARENA_IMPLEMENTATION
/**
 * @brief Initialize an empty array list with arena allocator.
 * @param allocator Arena pointer.
 * @return Initialized AL_Str.
 */
AL_Str al_str_alloc_init_1(Arena *allocator);

/**
 * @brief Initialize array list with capacity and arena allocator.
 * @param capacity Initial capacity.
 * @param allocator Arena pointer.
 * @return Initialized AL_Str.
 */
AL_Str al_str_alloc_init_2(USize const capacity, Arena *allocator);

/**
 * @brief Initialize array list from data and size with arena allocator.
 * @param data Array of Str pointers.
 * @param data_size Number of elements.
 * @param allocator Arena pointer.
 * @return Initialized AL_Str.
 */
AL_Str al_str_alloc_init_3(Str *const data, USize const data_size, Arena *allocator);

/**
 * @brief Allocate a new AL_Str on the arena.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_Str.
 */
AL_Str* al_str_alloc_new_1(Arena *allocator);

/**
 * @brief Allocate a new AL_Str with capacity on the arena.
 * @param capacity Initial capacity.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_Str.
 */
AL_Str* al_str_alloc_new_2(USize const capacity, Arena *allocator);

/**
 * @brief Allocate a new AL_Str from data and size on the arena.
 * @param data Array of Str pointers.
 * @param data_size Number of elements.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_Str.
 */
AL_Str* al_str_alloc_new_3(Str *const data, USize const data_size, Arena *allocator);
#endif // ARENA_IMPLEMENTATION

/**
 * @brief Add a Str pointer at the specified index.
 * @param self Pointer to AL_Str.
 * @param data Pointer to Str.
 * @param index Index to insert at.
 */
void al_str_add(AL_Str *const self, Str *const data, USize const index);

/**
 * @brief Add a Str pointer at the beginning.
 * @param self Pointer to AL_Str.
 * @param data Pointer to Str.
 */
void al_str_add_first(AL_Str *const self, Str *const data);

/**
 * @brief Add a Str pointer at the end.
 * @param self Pointer to AL_Str.
 * @param data Pointer to Str.
 */
void al_str_add_last(AL_Str *const self, Str *const data);

/**
 * @brief Get the Str pointer at the specified index.
 * @param self Pointer to AL_Str.
 * @param index Index to access.
 * @return Pointer to Str at index.
 */
Str* al_str_at(AL_Str const *const self, USize const index);

/**
 * @brief Get the last Str pointer in the list.
 * @param self Pointer to AL_Str.
 * @return Pointer to last Str.
 */
Str* al_str_back(AL_Str const *const self);

void al_str_clear(AL_Str *const self);

/**
 * @brief Delete and free the list.
 * @param self Address of AL_Str pointer.
 */
void al_str_delete(AL_Str **const self);

/**
 * @brief Check if the list is empty.
 * @param self Pointer to AL_Str.
 * @return true if empty, false otherwise.
 */
bool al_str_empty(AL_Str const *const self);

/**
 * @brief Get the first Str pointer in the list.
 * @param self Pointer to AL_Str.
 * @return Pointer to first Str.
 */
Str* al_str_front(AL_Str const *const self);

/**
 * @brief Get the capacity pointer.
 * @param self Pointer to AL_Str.
 * @return Pointer to capacity value.
 */
USize al_str_get_capacity(AL_Str const *const self);

/**
 * @brief Get the data array pointer.
 * @param self Pointer to AL_Str.
 * @return Pointer to data array.
 */
Str* al_str_get_data(AL_Str const *const self);

/**
 * @brief Get the size pointer.
 * @param self Pointer to AL_Str.
 * @return Pointer to size value.
 */
USize al_str_get_size(AL_Str const *const self);

/**
 * @brief Initialize an empty array list.
 * @return Initialized AL_Str.
 */
AL_Str al_str_init_1(void);

/**
 * @brief Initialize array list with capacity.
 * @param capacity Initial capacity.
 * @return Initialized AL_Str.
 */
AL_Str al_str_init_2(USize const capacity);

/**
 * @brief Initialize array list from data and size.
 * @param data Array of Str pointers.
 * @param data_size Number of elements.
 * @return Initialized AL_Str.
 */
AL_Str al_str_init_3(Str *const data, USize const data_size);

/**
 * @brief Allocate a new AL_Str on the heap.
 * @return Pointer to new AL_Str.
 */
AL_Str* al_str_new_1(void);

/**
 * @brief Allocate a new AL_Str with capacity on the heap.
 * @param capacity Initial capacity.
 * @return Pointer to new AL_Str.
 */
AL_Str* al_str_new_2(USize const capacity);

/**
 * @brief Allocate a new AL_Str from data and size on the heap.
 * @param data Array of Str pointers.
 * @param data_size Number of elements.
 * @return Pointer to new AL_Str.
 */
AL_Str* al_str_new_3(Str *const data, USize const data_size);

/**
 * @brief Release all memory and reset the list.
 * @param self Pointer to AL_Str.
 */
void al_str_uninit(AL_Str *const self);

/**
 * @brief Remove the Str pointer at the specified index.
 * @param self Pointer to AL_Str.
 * @param index Index to remove.
 */
void al_str_remove(AL_Str *const self, USize const index);

/**
 * @brief Remove the first Str pointer in the list.
 * @param self Pointer to AL_Str.
 */
void al_str_remove_first(AL_Str *const self);

/**
 * @brief Remove the last Str pointer in the list.
 * @param self Pointer to AL_Str.
 */
void al_str_remove_last(AL_Str *const self);

/**
 * @brief Reserve capacity for the list.
 * @param self Pointer to AL_Str.
 * @param capacity New capacity.
 */
void al_str_reserve(AL_Str *const self, USize const capacity);

/**
 * @brief Shrink the list to fit its size.
 * @param self Pointer to AL_Str.
 */
void al_str_shrink(AL_Str *const self);

#endif // CONTAINER_ARRAYLINKEDLIST_STR_H
// @audited cfw memsec=c7824a612ca6