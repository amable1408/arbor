/*
 * al_void.h - Dynamic array list of void* for the C Libraries Framework
 *
 * Features:
 *   - Dynamic, growable array of non-owning void* pointers
 *   - Arena or heap allocation support
 *   - Add, remove, access, and manage pointer elements efficiently
 *
 * Usage Example:
 *   @code
 *   AL_Void list = al_void_init_1();
 *   al_void_add_last(&list, some_pointer);
 *   void *value = *al_void_at(&list, 0);
 *   al_void_uninit(&list);
 *   @endcode
 *
 * Ownership:
 *   The list stores raw pointers and never owns, copies, or frees the pointed-to
 *   objects; only the backing array is managed. The caller owns the elements.
 *
 * Error Handling:
 *   All functions check for null pointers and invalid arguments. If invalid, the function returns early and logs an error.
 *
 * Thread Safety:
 *   Not thread-safe. Caller must synchronize if used from multiple threads.
 *
 * See al_void.c for implementation details.
 */

#ifndef CONTAINER_ARRAYLINKEDLIST_VOID_H
#define CONTAINER_ARRAYLINKEDLIST_VOID_H

#include <util/allocator/allocator.h>

/**
 * @brief Dynamic array list of void* pointers.
 */
typedef struct {
#ifdef ARENA_IMPLEMENTATION
    Arena   *allocator; /**< Arena allocator pointer (if used) */
#endif // ARENA_IMPLEMENTATION
    USize   capacity;   /**< Allocated capacity */
    void**  data;       /**< Array of void* pointers */
    USize   size;       /**< Number of elements */
} AL_Void;

#ifdef ARENA_IMPLEMENTATION
/**
 * @brief Initialize an empty array list with arena allocator.
 * @param allocator Arena pointer.
 * @return Initialized AL_Void.
 */
AL_Void al_void_alloc_init_1(Arena *allocator);

/**
 * @brief Initialize array list with capacity and arena allocator.
 * @param capacity Initial capacity.
 * @param allocator Arena pointer.
 * @return Initialized AL_Void.
 */
AL_Void al_void_alloc_init_2(USize const capacity, Arena *allocator);

/**
 * @brief Initialize array list from data and size with arena allocator.
 * @param data Array of void* pointers.
 * @param data_size Number of elements.
 * @param allocator Arena pointer.
 * @return Initialized AL_Void.
 */
AL_Void al_void_alloc_init_3(void **const data, USize const data_size, Arena *allocator);

/**
 * @brief Allocate a new AL_Void on the arena.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_Void.
 */
AL_Void* al_void_alloc_new_1(Arena *allocator);

/**
 * @brief Allocate a new AL_Void with capacity on the arena.
 * @param capacity Initial capacity.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_Void.
 */
AL_Void* al_void_alloc_new_2(USize const capacity, Arena *allocator);

/**
 * @brief Allocate a new AL_Void from data and size on the arena.
 * @param data Array of void* pointers.
 * @param data_size Number of elements.
 * @param allocator Arena pointer.
 * @return Pointer to new AL_Void.
 */
AL_Void* al_void_alloc_new_3(void **const data, USize const data_size, Arena *allocator);
#endif // ARENA_IMPLEMENTATION

/**
 * @brief Add a pointer at the specified index.
 * @param self Pointer to AL_Void.
 * @param data Pointer to add.
 * @param index Index to insert at.
 */
void al_void_add(AL_Void *const self, void *const data, USize const index);

/**
 * @brief Add a pointer at the beginning.
 * @param self Pointer to AL_Void.
 * @param data Pointer to add.
 */
void al_void_add_first(AL_Void *const self, void *const data);

/**
 * @brief Add a pointer at the end.
 * @param self Pointer to AL_Void.
 * @param data Pointer to add.
 */
void al_void_add_last(AL_Void *const self, void *const data);

/**
 * @brief Get the slot at the specified index.
 * @param self Pointer to AL_Void.
 * @param index Index to access.
 * @return Address of the pointer slot at index.
 */
void** al_void_at(AL_Void const *const self, USize const index);

/**
 * @brief Get the last slot in the list.
 * @param self Pointer to AL_Void.
 * @return Address of the last pointer slot.
 */
void** al_void_back(AL_Void const *const self);

/**
 * @brief Remove all elements from the list.
 * @param self Pointer to AL_Void.
 */
void al_void_clear(AL_Void *const self);

/**
 * @brief Delete and free the list.
 * @param self Address of AL_Void pointer.
 */
void al_void_delete(AL_Void **const self);

/**
 * @brief Check if the list is empty.
 * @param self Pointer to AL_Void.
 * @return true if empty, false otherwise.
 */
bool al_void_empty(AL_Void const *const self);

/**
 * @brief Get the first slot in the list.
 * @param self Pointer to AL_Void.
 * @return Address of the first pointer slot.
 */
void** al_void_front(AL_Void const *const self);

/**
 * @brief Get the capacity of the list.
 * @param self Pointer to AL_Void.
 * @return Allocated capacity.
 */
USize al_void_get_capacity(AL_Void const *const self);

/**
 * @brief Get the data array pointer.
 * @param self Pointer to AL_Void.
 * @return Pointer to the backing array.
 */
void** al_void_get_data(AL_Void const *const self);

/**
 * @brief Get the number of elements in the list.
 * @param self Pointer to AL_Void.
 * @return Number of elements.
 */
USize al_void_get_size(AL_Void const *const self);

/**
 * @brief Initialize an empty array list.
 * @return Initialized AL_Void.
 */
AL_Void al_void_init_1(void);

/**
 * @brief Initialize array list with capacity.
 * @param capacity Initial capacity.
 * @return Initialized AL_Void.
 */
AL_Void al_void_init_2(USize const capacity);

/**
 * @brief Initialize array list from data and size.
 * @param data Array of void* pointers.
 * @param data_size Number of elements.
 * @return Initialized AL_Void.
 */
AL_Void al_void_init_3(void **const data, USize const data_size);

/**
 * @brief Allocate a new AL_Void on the heap.
 * @return Pointer to new AL_Void.
 */
AL_Void* al_void_new_1(void);

/**
 * @brief Allocate a new AL_Void with capacity on the heap.
 * @param capacity Initial capacity.
 * @return Pointer to new AL_Void.
 */
AL_Void* al_void_new_2(USize const capacity);

/**
 * @brief Allocate a new AL_Void from data and size on the heap.
 * @param data Array of void* pointers.
 * @param data_size Number of elements.
 * @return Pointer to new AL_Void.
 */
AL_Void* al_void_new_3(void **const data, USize const data_size);

/**
 * @brief Remove the pointer at the specified index.
 * @param self Pointer to AL_Void.
 * @param index Index to remove.
 */
void al_void_remove(AL_Void *const self, USize const index);

/**
 * @brief Remove the first pointer in the list.
 * @param self Pointer to AL_Void.
 */
void al_void_remove_first(AL_Void *const self);

/**
 * @brief Remove the last pointer in the list.
 * @param self Pointer to AL_Void.
 */
void al_void_remove_last(AL_Void *const self);

/**
 * @brief Reserve capacity for the list.
 * @param self Pointer to AL_Void.
 * @param capacity New capacity.
 */
void al_void_reserve(AL_Void *const self, USize const capacity);

/**
 * @brief Shrink the list to fit its size.
 * @param self Pointer to AL_Void.
 */
void al_void_shrink(AL_Void *const self);

/**
 * @brief Release the backing array and reset the list.
 * @param self Pointer to AL_Void.
 */
void al_void_uninit(AL_Void *const self);

#endif // CONTAINER_ARRAYLINKEDLIST_VOID_H
// @audited cfw style=2adbb4263d25 test=2adbb4263d25