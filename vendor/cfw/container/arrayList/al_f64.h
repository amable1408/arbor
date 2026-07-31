/*
 * al_f64.h - Dynamic array list of F64 for the C Libraries Framework
 *
 * Features:
 *   - Dynamic, growable array of F64 (float) values
 *   - Arena or heap allocation support
 *   - Add, remove, access, and manage F64 elements efficiently
 *
 * Usage Example:
 *   @code
 *   AL_F64 list = al_f64_init_1();
 *   al_f64_add_last(&list, 3.14f);
 *   F64 *val = al_f64_at(&list, 0);
 *   al_f64_uninit(&list);
 *   @endcode
 *
 * Error Handling:
 *   All functions check for null pointers and invalid arguments. If invalid, the function returns early and logs an error.
 *
 * Thread Safety:
 *   Not thread-safe. Caller must synchronize if used from multiple threads.
 *
 * See al_f64.c for implementation details.
 */

#ifndef CONTAINER_ARRAYLINKEDLIST_F64_H
#define CONTAINER_ARRAYLINKEDLIST_F64_H

#include <util/allocator/allocator.h>

/**
 * @brief Dynamic array list of F64 values.
 */
typedef struct {
#ifdef ARENA_IMPLEMENTATION
    Arena   *allocator; /**< Arena allocator pointer (if used) */
#endif // ARENA_IMPLEMENTATION
    USize   capacity;   /**< Allocated capacity */
    F64*    data;       /**< Array of F64 values */
    USize   size;       /**< Number of elements */
} AL_F64;

#ifdef ARENA_IMPLEMENTATION
/**
 * @brief Initialize an empty array list with arena allocator.
 * @param allocator Arena pointer.
 * @return Initialized AL_F64.
 */
AL_F64 al_f64_alloc_init_1(Arena *allocator);

/**
 * @brief Initialize array list with capacity and arena allocator.
 * @param capacity Initial capacity.
 * @param allocator Arena pointer.
 * @return Initialized AL_F64.
 */
AL_F64 al_f64_alloc_init_2(USize const capacity, Arena *allocator);

/**
 * @brief Initialize array list from data and size with arena allocator.
 * @param data Array of F64 values.
 * @param data_size Number of elements.
 * @param allocator Arena pointer.
 * @return Initialized AL_F64.
 */
AL_F64 al_f64_alloc_init_3(F64 *const data, USize const data_size, Arena *allocator);

/**
 * @brief Allocate a new AL_F64 on the arena.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_F64.
 */
AL_F64* al_f64_alloc_new_1(Arena *allocator);

/**
 * @brief Allocate a new AL_F64 with capacity on the arena.
 * @param capacity Initial capacity.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_F64.
 */
AL_F64* al_f64_alloc_new_2(USize const capacity, Arena *allocator);

/**
 * @brief Allocate a new AL_F64 from data and size on the arena.
 * @param data Array of F64 values.
 * @param data_size Number of elements.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_F64.
 */
AL_F64* al_f64_alloc_new_3(F64 *const data, USize const data_size, Arena *allocator);
#endif // ARENA_IMPLEMENTATION

/**
 * @brief Add a value at the specified index.
 * @param self Pointer to AL_F64.
 * @param data Value to add.
 * @param index Index to insert at.
 */
void al_f64_add(AL_F64 *const self, F64 const data, USize const index);

/**
 * @brief Add a value at the beginning.
 * @param self Pointer to AL_F64.
 * @param data Value to add.
 */
void al_f64_add_first(AL_F64 *const self, F64 const data);

/**
 * @brief Add a value at the end.
 * @param self Pointer to AL_F64.
 * @param data Value to add.
 */
void al_f64_add_last(AL_F64 *const self, F64 const data);

/**
 * @brief Get the value at the specified index.
 * @param self Pointer to AL_F64.
 * @param index Index to access.
 * @return Pointer to value at index.
 */
F64* al_f64_at(AL_F64 const *const self, USize const index);

/**
 * @brief Get the last value in the list.
 * @param self Pointer to AL_F64.
 * @return Pointer to last value.
 */
F64* al_f64_back(AL_F64 const *const self);

/**
 * @brief Remove all elements from the list.
 * @param self Pointer to AL_F64.
 */
void al_f64_clear(AL_F64 *const self);

/**
 * @brief Delete and free the list.
 * @param self Address of AL_F64 pointer.
 */
void al_f64_delete(AL_F64 **const self);

/**
 * @brief Check if the list is empty.
 * @param self Pointer to AL_F64.
 * @return true if empty, false otherwise.
 */
bool al_f64_empty(AL_F64 const *const self);

/**
 * @brief Get the first value in the list.
 * @param self Pointer to AL_F64.
 * @return Pointer to first value.
 */
F64* al_f64_front(AL_F64 const *const self);

/**
 * @brief Get the capacity pointer.
 * @param self Pointer to AL_F64.
 * @return Pointer to capacity value.
 */
USize al_f64_get_capacity(AL_F64 const *const self);

/**
 * @brief Get the data array pointer.
 * @param self Pointer to AL_F64.
 * @return Pointer to data array.
 */
F64* al_f64_get_data(AL_F64 const *const self);

/**
 * @brief Get the size pointer.
 * @param self Pointer to AL_F64.
 * @return Pointer to size value.
 */
USize al_f64_get_size(AL_F64 const *const self);

/**
 * @brief Initialize an empty array list.
 * @return Initialized AL_F64.
 */
AL_F64 al_f64_init_1(void);

/**
 * @brief Initialize array list with capacity.
 * @param capacity Initial capacity.
 * @return Initialized AL_F64.
 */
AL_F64 al_f64_init_2(USize const capacity);

/**
 * @brief Initialize array list from data and size.
 * @param data Array of F64 values.
 * @param data_size Number of elements.
 * @return Initialized AL_F64.
 */
AL_F64 al_f64_init_3(F64 *const data, USize const data_size);

/**
 * @brief Allocate a new AL_F64 on the heap.
 * @return Pointer to new AL_F64.
 */
AL_F64* al_f64_new_1(void);

/**
 * @brief Allocate a new AL_F64 with capacity on the heap.
 * @param capacity Initial capacity.
 * @return Pointer to new AL_F64.
 */
AL_F64* al_f64_new_2(USize const capacity);

/**
 * @brief Allocate a new AL_F64 from data and size on the heap.
 * @param data Array of F64 values.
 * @param data_size Number of elements.
 * @return Pointer to new AL_F64.
 */
AL_F64* al_f64_new_3(F64 *const data, USize const data_size);

/**
 * @brief Remove the value at the specified index.
 * @param self Pointer to AL_F64.
 * @param index Index to remove.
 */
void al_f64_remove(AL_F64 *const self, USize const index);

/**
 * @brief Remove the first value in the list.
 * @param self Pointer to AL_F64.
 */
void al_f64_remove_first(AL_F64 *const self);

/**
 * @brief Remove the last value in the list.
 * @param self Pointer to AL_F64.
 */
void al_f64_remove_last(AL_F64 *const self);

/**
 * @brief Reserve capacity for the list.
 * @param self Pointer to AL_F64.
 * @param capacity New capacity.
 */
void al_f64_reserve(AL_F64 *const self, USize const capacity);

/**
 * @brief Shrink the list to fit its size.
 * @param self Pointer to AL_F64.
 */
void al_f64_shrink(AL_F64 *const self);

void al_f64_uninit(AL_F64 *const self);

#endif // CONTAINER_ARRAYLINKEDLIST_F64_H
// @audited cfw memsec=d08499247c69