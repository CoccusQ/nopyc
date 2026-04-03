#ifndef NOPYC_H_
#define NOPYC_H_
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <setjmp.h>
#include <math.h>

#define TAG_OBJ  0xFFFF000000000000ULL
#define TAG_INT  0xFFFE000000000000ULL
#define TAG_CHAR 0xFFFD000000000000ULL
#define TAG_FUNC 0xFFFC000000000000ULL
#define TAG_PTR  0xFFFB000000000000ULL
#define TAG_BOOL 0xFFFA000000000000ULL
#define TAG_NIL  0xFFF9000000000000ULL

#define MASK_TAG  0xFFFF000000000000ULL
#define MASK_BOOL 0x000000000000000FULL
#define MASK_INT  0x00000000FFFFFFFFULL
#define MASK_CHAR 0x00000000FFFFFFFFULL
#define MASK_OBJ  0x0000FFFFFFFFFFFFULL
#define MASK_FUNC 0x0000FFFFFFFFFFFFULL
#define MASK_PTR  0x0000FFFFFFFFFFFFULL

#define POOL_MAX_SIZE  4096
#define NEST_MAX_DEPTH 64
#define SHOW_MAX_DEPTH 8

#define LIST_MIN_CAP 4
#define MAP_MIN_CAP  16

#define PANIC_OUTPUT stderr

typedef enum ErrorType {
    NoError = 0,
    TypeError,
    ValueError,
    IndexError,
    MathError,
    PoolError,
    RuntimeError
} ErrorType;

#define ERR_MSG_BUF_SIZE 1024

typedef struct ExceptionCtx {
    jmp_buf checkpoint[NEST_MAX_DEPTH];
    int     saved_depth[NEST_MAX_DEPTH];
    int     err_type;
    int     top;
    char    err_msg[ERR_MSG_BUF_SIZE];
} ExceptionCtx;

ExceptionCtx *get_global_exception_ctx();
void force_cleanup_to_depth(int depth);
void try_begin();
void try_end();

#define try  \
    for (int _done = (try_begin(), 0); !_done; _done++, try_end()) \
        if (setjmp(get_global_exception_ctx()->checkpoint[get_global_exception_ctx()->top]) == 0)

#define catch(error_type) else if (get_global_exception_ctx()->err_type == (error_type))

#define panic(error_type, ...) do {                                 \
    ExceptionCtx *__tmp_ctx = get_global_exception_ctx();           \
    if (__tmp_ctx->top <= 0) {                                      \
        fprintf(stderr, "[FATAL] No try block found for panic!\n"); \
        exit(EXIT_FAILURE);                                         \
    }                                                               \
    fprintf(PANIC_OUTPUT,                                           \
            "[" #error_type "] At %s:%d in %s():\n  ->",            \
            __FILE__, __LINE__, __func__);                          \
    fprintf(PANIC_OUTPUT, __VA_ARGS__);                             \
    fprintf(PANIC_OUTPUT, "\n");                                    \
    snprintf(__tmp_ctx->err_msg, ERR_MSG_BUF_SIZE, __VA_ARGS__);    \
    force_cleanup_to_depth(__tmp_ctx->saved_depth[__tmp_ctx->top]); \
    __tmp_ctx->err_type = (error_type);                             \
    longjmp(__tmp_ctx->checkpoint[__tmp_ctx->top], (error_type));   \
} while (0)

static inline void *npc_malloc(size_t size) {
    void *new_ptr = malloc(size);
    if (new_ptr == NULL)
        panic(RuntimeError, "malloc(): out of memory");
    return new_ptr;
}

static inline void *npc_realloc(void *ptr, size_t size) {
    void *new_ptr = realloc(ptr, size);
    if (new_ptr == NULL)
        panic(RuntimeError, "realloc(): out of memory");
    return new_ptr;
}

typedef union var {
    double   d;
    uint64_t u;
} var;

#define nil ((var){.u = TAG_NIL})

typedef struct Interface {
    const char *name;
    const size_t obj_sz;
    var  (*copy)(var self);
    void (*gc)(var self);
    var  (*add)(var self, var other);
    var  (*sub)(var self, var other);
    var  (*mul)(var self, var other);
    var  (*div)(var self, var other);
    var  (*eq)(var self, var other);
    var  (*lt)(var self, var other);
    var  (*le)(var self, var other);
    var  (*len)(var self);
    var  (*str)(var self);
    void (*show)(var self);
    var  (*call)(var self, int argc, var *args);
    var  (*get)(var self, var key);
    var  (*set)(var self, var key, var value);
} Interface;

#define methods(T)  const Interface T##_VTable
#define typeinfo(T) .name = #T, .obj_sz = sizeof(T)

typedef struct Header {
    const Interface *vtable;
    uint8_t lifetime;
} Header;

typedef struct AutoreleasePool {
    var objs[POOL_MAX_SIZE];
    int marks[NEST_MAX_DEPTH];
    int top;
    int depth;
} AutoreleasePool;

static inline bool is_double(var v) { return v.u < TAG_NIL; }
static inline bool is_int(var v) { return (v.u & MASK_TAG) == TAG_INT; }
static inline bool is_char(var v) { return (v.u & MASK_TAG) == TAG_CHAR; }
static inline bool is_num(var v) { return is_double(v) || is_int(v); }
static inline bool is_obj(var v) { return (v.u & MASK_TAG) == TAG_OBJ; }
static inline bool is_func(var v) { return (v.u & MASK_TAG) == TAG_FUNC; }
static inline bool is_ptr(var v) { return (v.u & MASK_TAG) == TAG_PTR; }
static inline bool is_bool(var v) { return (v.u & MASK_TAG) == TAG_BOOL; }
static inline bool is_true(var v) { return is_bool(v) && (bool)(v.u & MASK_BOOL); }
static inline bool is_false(var v) { return is_bool(v) && !(bool)(v.u & MASK_BOOL); }
static inline bool is_nil(var v) { return (v.u & MASK_TAG) == TAG_NIL; }

static inline var box_double(double d) { return (var){.d = d}; }
static inline var box_int(int32_t i) { return (var){.u = TAG_INT | (uint32_t)i}; }
static inline var box_char(int32_t c) { return (var){.u = TAG_CHAR | (uint32_t)c}; }
static inline var box_obj(void *p) { return (var){.u = TAG_OBJ | ((uintptr_t)p & MASK_OBJ)}; }
static inline var box_func(void *p) { return (var){.u = TAG_FUNC | ((uintptr_t)p & MASK_FUNC)}; }
static inline var box_ptr(void *p) { return (var){.u = TAG_PTR | ((uintptr_t)p & MASK_PTR)}; }
static inline var box_bool(bool b) { return (var){.u = TAG_BOOL | (uint64_t)b}; }

static inline double  unbox_double(var v) { return v.d; }
static inline int32_t unbox_int(var v) { return (int32_t)(v.u & MASK_INT); }
static inline int32_t unbox_char(var v) { return (int32_t)(v.u & MASK_CHAR); }
static inline void   *unbox_obj(var v) { return (void *)(v.u & MASK_OBJ); }
static inline void   *unbox_func(var v) { return (void *)(v.u & MASK_FUNC); }
static inline void   *unbox_ptr(var v) { return (void *)(v.u & MASK_PTR); }
static inline bool    unbox_bool(var v) { return (bool)(v.u & MASK_BOOL); }

static inline Header *get_header(void *obj) { return ((Header *)obj) - 1; }

static inline const char *type_of(var v) {
    if (v.u < TAG_NIL) return "double";
    switch (v.u & MASK_TAG) {
        case TAG_NIL : return "nil";
        case TAG_INT : return "int";
        case TAG_CHAR: return "char";
        case TAG_BOOL: return "bool";
        case TAG_FUNC: return "function";
        case TAG_PTR : return "pointer";
        case TAG_OBJ : {
            Header *h = get_header(unbox_obj(v));
            return (h->vtable && h->vtable->name) ? h->vtable->name : "object";
        }
    }
    return "unknown";
}

static inline var double_new(double d) { return (var){.d = d}; }
static inline var int_new(int32_t i) { return box_int(i); }
static inline var char_new(int32_t c) { return box_char(c); }
static inline var bool_new(bool b) { return box_bool(b); }
static inline var func_new(void *p) { return box_func(p); }

#define new(T, ...) T##_new(__VA_ARGS__)

var val_add(var a, var b);
var val_sub(var a, var b);
var val_mul(var a, var b);
var val_div(var a, var b);
var val_eq(var a, var b);
var val_lt(var a, var b);
var val_le(var a, var b);

static inline var val_not(var v) { return box_bool(is_false(v)); }
static inline var val_ne(var a, var b) { return val_not(val_eq(a, b)); }
static inline var val_gt(var a, var b) { return val_lt(b, a); }
static inline var val_ge(var a, var b) { return val_le(b, a); }
static inline var val_min(var a, var b) { return is_true(val_lt(a, b)) ? a : b; }
static inline var val_max(var a, var b) { return is_true(val_lt(a, b)) ? b : a; }

var  val_len(var v);
var  val_str(var v);
void val_show(var v);
var  val_call_argc(var v, int argc, var *args);
var  val_get(var v, var key);
var  val_set(var v, var key, var value);

#define val_call(v, ...) \
    val_call_argc(v, sizeof((var[]){__VA_ARGS__}) / sizeof(var), (var[]){__VA_ARGS__})

#define print(...) do {                                      \
    var __tmp_args[] = {__VA_ARGS__};                        \
    int __tmp_argc = sizeof(__tmp_args) / sizeof(var);       \
    for (int __tmp_i = 0; __tmp_i < __tmp_argc; __tmp_i++) { \
        val_show(__tmp_args[__tmp_i]);                       \
        putchar(__tmp_i < __tmp_argc - 1 ? ' ' : '\n');     \
    }                                                        \
} while (0)

AutoreleasePool *get_global_pool();

static inline var val_keep(var v) {
    if (is_obj(v)) {
        Header *h = get_header(unbox_obj(v));
        h->lifetime = 1;
    }
    return v;
}

static inline var val_keep_for(var v, uint8_t n) {
    if (is_obj(v)) {
        AutoreleasePool *global_pool = get_global_pool();
        Header *h = get_header(unbox_obj(v));
        h->lifetime = (n > global_pool->depth ? global_pool->depth : n);
    }
    return v;
}

static inline var val_global(var v) {
    if (is_obj(v)) {
        AutoreleasePool *global_pool = get_global_pool();
        Header *h = get_header(unbox_obj(v));
        h->lifetime = global_pool->depth;
    }
    return v;
}

var autorelease(var v);

void *raw_alloc_obj(size_t user_sz, const Interface *vtable);

#define alloc_obj(T) autorelease(box_obj(raw_alloc_obj(sizeof(T), &T##_VTable))) 

var val_copy(var v);
var val_move(var *v);

void scope_begin();
void scope_end();

#define scope for (int _i = (scope_begin(), 0); !_i; _i++, scope_end()) 

int npc_main(int argc, char *argv[]);
#define main(...)                                                      \
    main(int argc, char *argv[]) {                                     \
        scope_begin();                                                 \
        volatile int _res = 0;                                         \
        try {                                                          \
            _res = npc_main(argc, argv);                               \
        } else {                                                       \
            fprintf(PANIC_OUTPUT, "\n---------FATAL EXIT---------\n"); \
            _res = EXIT_FAILURE;                                       \
        }                                                              \
        scope_end();                                                   \
        return _res;                                                   \
    }                                                                  \
    int npc_main(int argc, char *argv[])

typedef struct String {
    int32_t  len;
    uint32_t hash;
    char     data[];
} String;

var  String_new(const char *cstr);
var  String_new_len(const char *cstr, size_t len);
var  String_intern(const char *data, size_t len);
var  String_format(const char *fmt, ...);
var  String_copy(var self);
var  String_get(var self, var index);
var  String_split(var self, var separator);
var  String_join(var separator, var list);
var  String_to_list(var self);
var  String_to_number(var self);

var  String_add(var self, var other);
var  String_eq(var self, var other);
var  String_lt(var self, var other);
var  String_le(var self, var other);
var  String_len(var self);
var  String_str(var self);
void String_show(var self);

extern const Interface String_VTable;

static inline bool is_string(var v) {
    if (!is_obj(v)) return false;
    Header *h = get_header(unbox_obj(v));
    return (h->vtable == &String_VTable);
}

#define unbox_string(s) ((String *)unbox_obj(s))

typedef struct List {
    var     *items;
    int32_t  len;
    uint32_t cap;
} List;

var  List_new_items(int32_t cnt, var *items);

#define List_new(...) List_new_items(sizeof((var[]){__VA_ARGS__}) / sizeof(var), (var[]){__VA_ARGS__})

var  List_copy(var self);
void List_append(var self, var item);
var  List_pop(var self);
var  List_find(var self, var value);
var  List_insert(var self, var index, var value);
var  List_remove(var self, var index);
var  List_get(var self, var index);
var  List_set(var self, var index, var value);

var  List_add(var self, var other);
var  List_eq(var self, var other);
var  List_lt(var self, var other);
var  List_le(var self, var other);
var  List_len(var self);
void List_gc(var self);

extern const Interface List_VTable;

static inline bool is_list(var v) {
    if (!is_obj(v)) return false;
    Header *h = get_header(unbox_obj(v));
    return (h->vtable == &List_VTable);
}

typedef struct MapEntry {
    var key;
    var value;
} MapEntry;

typedef struct Map {
    MapEntry *entries;
    int32_t   len;
    int32_t   used;
    uint32_t  cap;
} Map;

var Map_new();
var Map_copy(var self);
var Map_get(var self, var key);
var Map_set(var self, var key, var value);

var Map_len(var self);
void Map_gc(var self);

extern const Interface Map_VTable;

static inline bool is_map(var v) {
    if (!is_obj(v)) return false;
    Header *h = get_header(unbox_obj(v));
    return (h->vtable == &Map_VTable);
}

#define foreach(item, container) for (var                  \
     __c_##item   = (container),                           \
     _i_##item##_ = box_int(0),                            \
     __n_##item   = val_len(__c_##item);                   \
     is_true(val_lt(_i_##item##_, __n_##item));            \
     _i_##item##_ = box_int(unbox_int(_i_##item##_) + 1))  \
     for (var                                              \
          __f_##item = box_bool(true),                     \
          item       = val_get(__c_##item, _i_##item##_);  \
          is_true(__f_##item);                             \
          __f_##item = box_bool(false))

var Json_parse(const char *json);

#define NPC_ABBREV
#ifdef NPC_ABBREV

#define newD(d) box_double(d)
#define newI(i) box_int(i)
#define newC(c) box_char(c)
#define newB(b) box_bool(b)
#define newF(p) box_func(p)
#define newP(p) box_ptr(p)
#define newS(s) String_new(s)
#define newL(...) List_new(__VA_ARGS__)
#define newM(...) Map_new(__VA_ARGS__)

#define func(v, signature) ((signature)unbox_func(v))

#endif // NPC_ABBREV

#ifdef NPC_IMPLEMENTATION

var val_add(var a, var b) {
    if (is_num(a) && is_num(b)) {
        if (is_double(a) || is_double(b)) {
            double da = is_double(a) ? unbox_double(a) : (double)unbox_int(a);
            double db = is_double(b) ? unbox_double(b) : (double)unbox_int(b);
            return box_double(da + db);
        }
        return box_int(unbox_int(a) + unbox_int(b));
    }
    if ((is_char(a) || is_int(a)) && (is_char(b) || is_int(b)))
        return box_char(unbox_int(a) + unbox_int(b));
    if (is_bool(a) && is_bool(b))
        return box_bool(unbox_bool(a) || unbox_bool(b));
    if (is_obj(a) && is_obj(b)) {
        Header *ha = get_header(unbox_obj(a));
        Header *hb = get_header(unbox_obj(b));
        if (ha->vtable == hb->vtable && ha->vtable->add)
            return ha->vtable->add(a, b);
    }
    panic(TypeError, "'add' not support between '%s' and '%s'", type_of(a), type_of(b));
}

var val_sub(var a, var b) {
    if (is_num(a) && is_num(b)) {
        if (is_double(a) || is_double(b)) {
            double da = is_double(a) ? unbox_double(a) : (double)unbox_int(a);
            double db = is_double(b) ? unbox_double(b) : (double)unbox_int(b);
            return box_double(da - db);
        }
        return box_int(unbox_int(a) - unbox_int(b));
    }
    if (is_bool(a) && is_bool(b))
        return box_bool(unbox_bool(a) && !unbox_bool(b));
    if (is_obj(a) && is_obj(b)) {
        Header *ha = get_header(unbox_obj(a));
        Header *hb = get_header(unbox_obj(b));
        if (ha->vtable == hb->vtable && ha->vtable->sub)
            return ha->vtable->sub(a, b);
    }
    panic(TypeError, "'sub' not support between '%s' and '%s'", type_of(a), type_of(b));
}

var val_mul(var a, var b) {
    if (is_num(a) && is_num(b)) {
        if (is_double(a) || is_double(b)) {
            double da = is_double(a) ? unbox_double(a) : (double)unbox_int(a);
            double db = is_double(b) ? unbox_double(b) : (double)unbox_int(b);
            return box_double(da * db);
        }
        return box_int(unbox_int(a) * unbox_int(b));
    }
    if (is_bool(a) && is_bool(b))
        return box_bool(unbox_bool(a) && unbox_bool(b));
    if (is_obj(a) && is_obj(b)) {
        Header *ha = get_header(unbox_obj(a));
        Header *hb = get_header(unbox_obj(b));
        if (ha->vtable == hb->vtable && ha->vtable->mul)
            return ha->vtable->mul(a, b);
    }
    panic(TypeError, "'mul' not support between '%s' and '%s'", type_of(a), type_of(b));
}

var val_div(var a, var b) {
    if (is_num(a) && is_num(b)) {
        if (is_double(a) || is_double(b)) {
            double db = is_double(b) ? unbox_double(b) : (double)unbox_int(b);
            if (db == 0.0)
                panic(MathError, "division by zero (float)");
            double da = is_double(a) ? unbox_double(a) : (double)unbox_int(a);
            return box_double(da / db);
        }
        int32_t ib = unbox_int(b);
        if (ib == 0)
            panic(MathError, "division by zero (int)");
        return box_int(unbox_int(a) / ib);
    }
    if (is_obj(a) && is_obj(b)) {
        Header *ha = get_header(unbox_obj(a));
        Header *hb = get_header(unbox_obj(b));
        if (ha->vtable == hb->vtable && ha->vtable->div)
            return ha->vtable->div(a, b);
    }
    panic(TypeError, "'div' not support between '%s' and '%s'", type_of(a), type_of(b));
}

var val_eq(var a, var b) {
    if (a.u== b.u) return box_bool(true);
    if (is_num(a) && is_num(b)) {
        if (is_double(a) || is_double(b)) {
            double da = is_double(a) ? unbox_double(a) : (double)unbox_int(a);
            double db = is_double(b) ? unbox_double(b) : (double)unbox_int(b);
            return box_bool(da == db);
        }
        return box_bool(unbox_int(a) == unbox_int(b));
    }
    if (is_char(a) && is_char(b))
        return box_bool(unbox_char(a) == unbox_char(b));
    if (is_bool(a) && is_bool(b))
        return box_bool(unbox_bool(a) == unbox_bool(b));
    if (is_obj(a) && is_obj(b)) {
        Header *ha = get_header(unbox_obj(a));
        Header *hb = get_header(unbox_obj(b));
        if (ha->vtable == hb->vtable && ha->vtable->eq)
            return ha->vtable->eq(a, b);
    }
    return box_bool(false);
}

var val_lt(var a, var b) {
    if (is_num(a) && is_num(b)) {
        if (is_double(a) || is_double(b)) {
            double da = is_double(a) ? unbox_double(a) : (double)unbox_int(a);
            double db = is_double(b) ? unbox_double(b) : (double)unbox_int(b);
            return box_bool(da < db);
        }
        return box_bool(unbox_int(a) < unbox_int(b));
    }
    if (is_obj(a) && is_obj(b)) {
        Header *ha = get_header(unbox_obj(a));
        Header *hb = get_header(unbox_obj(b));
        if (ha->vtable == hb->vtable && ha->vtable->lt)
            return ha->vtable->lt(a, b);
    }
    panic(TypeError, "'lt' not support between '%s' and '%s'", type_of(a), type_of(b));
}

var val_le(var a, var b) {
    if (is_num(a) && is_num(b)) {
        if (is_double(a) || is_double(b)) {
            double da = is_double(a) ? unbox_double(a) : (double)unbox_int(a);
            double db = is_double(b) ? unbox_double(b) : (double)unbox_int(b);
            return box_bool(da <= db);
        }
        return box_bool(unbox_int(a) <= unbox_int(b));
    }
    if (is_obj(a) && is_obj(b)) {
        Header *ha = get_header(unbox_obj(a));
        Header *hb = get_header(unbox_obj(b));
        if (ha->vtable == hb->vtable && ha->vtable->le)
            return ha->vtable->le(a, b);
    }
    panic(TypeError, "'le' not support between '%s' and '%s'", type_of(a), type_of(b));
}

var val_len(var v) {
    if (is_obj(v)) {
        Header *h = get_header(unbox_obj(v));
        if (h->vtable && h->vtable->len)
            return h->vtable->len(v);
    }
    panic(TypeError, "type '%s' has no len()", type_of(v));
}

void val_show_recursive(var v, int depth) {
    if (is_nil(v)) printf("nil");
    else if (is_int(v)) printf("%d", unbox_int(v));
    else if (is_double(v)) printf("%g", unbox_double(v));
    else if (is_char(v)) printf("%c", unbox_char(v));
    else if (is_bool(v)) printf("%s", unbox_bool(v) ? "true" : "false");
    else if (is_func(v)) printf("<function 0x%p>", unbox_func(v));
    else if (is_ptr(v)) printf("<pointer 0x%p>", unbox_ptr(v));
    else if (is_obj(v)) {
        void *obj = unbox_obj(v);
        Header* h = get_header(obj);
        if (h->vtable == &List_VTable) {
            if (depth > SHOW_MAX_DEPTH) {
                printf("[...]");
                return;
            }
            List *l = (List *)obj;
            printf("[");
            for (int32_t i = 0; i < l->len; i++) {
                var tmp = l->items[i];
                char mark = is_char(tmp) ? '\'' : is_string(tmp) ? '"' : 0;
                if (mark) putchar(mark);
                val_show_recursive(tmp, depth + 1);
                if (mark) putchar(mark);
                if (i < l->len - 1) printf(", ");
            }
            printf("]");
        } else if (h->vtable == &Map_VTable) {
            if (depth > SHOW_MAX_DEPTH) {
                printf("{...}");
                return;
            }
            Map *m = (Map *)obj;
            printf("{");
            uint32_t printed_cnt = 0;
            for (uint32_t i = 0; i < m->cap; i++) {
                var key = m->entries[i].key;
                if (is_nil(key)) continue;
                if (printed_cnt++ > 0) printf(", ");
                char mark = is_char(key) ? '\'' : is_string(key) ? '"' : 0;
                if (mark) putchar(mark);
                val_show_recursive(key, depth + 1);
                if (mark) putchar(mark);
                printf(": ");
                var value = m->entries[i].value;
                mark = is_char(value) ? '\'' : is_string(value) ? '"' : 0;
                if (mark) putchar(mark);
                val_show_recursive(value, depth + 1);
                if (mark) putchar(mark);
            }
            printf("}");
        } else if (h->vtable && h->vtable->show) h->vtable->show(v);
        else printf("<object '%s' at 0x%p>", h->vtable->name, obj);
    }
}

void val_show(var v) { val_show_recursive(v, 0); }

var val_call_argc(var v, int argc, var *args) {
    if (is_obj(v)) {
        Header *h = get_header(unbox_obj(v));
        if (h->vtable && h->vtable->call)
            return h->vtable->call(v, argc, args);
    }
    panic(TypeError, "type '%s' is not callable", type_of(v));
}

var val_get(var v, var key) {
    if (is_obj(v)) {
        Header *h = get_header(unbox_obj(v));
        if (h->vtable && h->vtable->get)
            return h->vtable->get(v, key);
    }
    panic(TypeError, "type '%s' is not getable", type_of(v));
}

var val_set(var v, var key, var value) {
    if (is_obj(v)) {
        Header *h = get_header(unbox_obj(v));
        if (h->vtable && h->vtable->set)
            return h->vtable->set(v, key, value);
    }
    panic(TypeError, "type '%s' is not setable", type_of(v));
}

static AutoreleasePool global_pool = {.top = 0, .depth = 0};

AutoreleasePool *get_global_pool() { return &global_pool; }

var autorelease(var v) {
    if (is_obj(v)) {
        if (global_pool.top >= POOL_MAX_SIZE)
            panic(PoolError, "capacity limit reached (max: %d)", POOL_MAX_SIZE);
        global_pool.objs[global_pool.top++] = v;
    }
    return v;
}

void *raw_alloc_obj(size_t user_sz, const Interface *vtable) {
    Header *h = (Header *)npc_malloc(sizeof(Header) + user_sz);
    h->vtable = vtable;
    h->lifetime = 0;
    return (void *)(h + 1);
}

var val_copy(var v) {
    if (!is_obj(v)) return v;
    Header *h = get_header(unbox_obj(v));
    if (h->vtable && h->vtable->copy)
        return h->vtable->copy(v);
    size_t sz = sizeof(Header) + h->vtable->obj_sz;
    Header *new_header = npc_malloc(sz);
    memcpy(new_header, h, sz);
    return autorelease(box_obj(new_header + 1));
}

var val_move(var *v) {
    if (!is_obj(*v)) return *v;
    void *new_obj = unbox_obj(*v);
    *v = nil;
    return box_obj(new_obj);
}

void val_destroy(var v) {
    if (!is_obj(v)) return;
    Header *h = get_header(unbox_obj(v));
    if (h->vtable && h->vtable->gc)
        h->vtable->gc(v);
    free(h);
}

void scope_begin() {
    if (global_pool.depth >= NEST_MAX_DEPTH)
        panic(PoolError, "nesting depth limit reached (max: %d)", NEST_MAX_DEPTH);
    global_pool.marks[global_pool.depth++] = global_pool.top;
}

void scope_end() {
    if (global_pool.depth <= 0) return;
    int start= global_pool.marks[--global_pool.depth];
    int top = global_pool.top;
    for (int i = top - 1; i >= start; i--) {
        var v = global_pool.objs[i];
        if (!is_obj(v)) continue;
        Header *h = get_header(unbox_obj(v));
        if (h->lifetime == 0) {
            val_destroy(v);
            global_pool.objs[i] = nil;
        }
    }
    int write_pos = start;
    for (int i = start; i < top; i++) {
        var v = global_pool.objs[i];
        if (!is_nil(v)) {
            Header *h = get_header(unbox_obj(v));
            h->lifetime--;
            global_pool.objs[write_pos++] = v;
        }
    }
    global_pool.top = write_pos;
}

static ExceptionCtx global_exception_ctx = {0};

ExceptionCtx *get_global_exception_ctx() { return &global_exception_ctx; }

void force_cleanup_to_depth(int depth) {
    while (global_pool.depth > depth) scope_end();
}

void try_begin() {
    if (global_exception_ctx.top >= NEST_MAX_DEPTH) {
        fprintf(PANIC_OUTPUT, "[FATAL] exception nesting limit reached (max: %d)\n", NEST_MAX_DEPTH);
        exit(EXIT_FAILURE);
    }
    global_exception_ctx.saved_depth[++global_exception_ctx.top] = global_pool.depth;
}

void try_end() {
    if (global_exception_ctx.top > 0) global_exception_ctx.top--;
}

methods (String) = {
    typeinfo(String),
    .copy = String_copy,
    .add  = String_add,
    .eq   = String_eq,
    .lt   = String_lt,
    .le   = String_le,
    .len  = String_len,
    .show = String_show,
    .get  = String_get
};

var int_str(var v) {
    char buf[16];
    int len = snprintf(buf, sizeof(buf), "%d", unbox_int(v));
    return String_new_len(buf, len);
}

var double_str(var v) {
    char buf[64];
    int len = snprintf(buf, sizeof(buf), "%g", unbox_double(v));
    return String_new_len(buf, len);
}

var char_str(var v) {
    char buf[2] = {unbox_char(v), '\0'};
    return String_new_len(buf, 2);
}

var val_str(var v) {
    if (is_nil(v)) return String_new("nil");
    if (is_bool(v)) return String_new(is_true(v) ? "true" : "false");
    if (is_double(v)) return double_str(v);
    if (is_int(v)) return int_str(v);
    if (is_char(v)) return char_str(v);
    if (is_obj(v)) {
        void *obj = unbox_obj(v);
        Header *h = get_header(obj);
        if (h->vtable && h->vtable->str) {
            return h->vtable->str(v);
        }
        char buf[64];
        int len = snprintf(buf, sizeof(buf), "<%s at 0x%p>", h->vtable->name, obj);
        return String_new_len(buf, len);
    }
    return String_new("unknown");
}

uint32_t string_hash_fnv1a(const char *data, size_t len) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < len; i++) {
        hash ^= (unsigned char)data[i];
        hash *= 16777619u;
    }
    return hash;
}

#define STRING_MAX_LEN INT_MAX
#define INTERN_MAX_LEN 128

var String_new_len(const char *cstr, size_t len) {
    if (len > STRING_MAX_LEN)
        panic(ValueError, "string length exceeds 2GB (size: %zu)", len);
    String *s = (String *)raw_alloc_obj(sizeof(String) + len + 1, &String_VTable);
    s->len = (int32_t)len;
    s->hash = string_hash_fnv1a(cstr, len);
    if (len > 0) memcpy(s->data, cstr, len);
    s->data[len] = '\0';
    return autorelease(box_obj(s));
}

var String_new(const char *cstr) {
    size_t len = strlen(cstr);
    if (len <= INTERN_MAX_LEN) return String_intern(cstr, len);
    else return String_new_len(cstr, len);
}

var String_get(var self, var index) {
    String *s = unbox_obj(self);
    int32_t i = unbox_int(index);
    if (i < 0) i += s->len;
    if (i < 0 || i >= s->len)
        panic(IndexError, "string index out of range");
    return box_char((unsigned char)(s->data[i]));
}

var String_copy(var self) { return self; }

var String_add(var self, var other) {
    String *s1 = unbox_obj(self);
    String *s2 = unbox_obj(other);
    size_t len = s1->len + s2->len;
    if (len > STRING_MAX_LEN)
        panic(ValueError, "string length exceeds 2GB (size: %zu)", len);
    String *s = raw_alloc_obj(sizeof(String) + len + 1, &String_VTable);
    s->len = (int32_t)len;
    memcpy(s->data, s1->data, s1->len);
    memcpy(s->data + s1->len, s2->data, s2->len + 1);
    s->hash = string_hash_fnv1a(s->data, len);
    return autorelease(box_obj(s));
}

var String_eq(var self, var other) {
    String *s1 = unbox_obj(self);
    String *s2 = unbox_obj(other);
    if (s1 == s2) return box_bool(true);
    if (s1->hash != s2->hash) return box_bool(false);
    if (s1->len != s2->len) return box_bool(false);
    return box_bool(memcmp(s1->data, s2->data, s1->len) == 0);
}

var String_lt(var self, var other) {
    String *s1 = unbox_obj(self);
    String *s2 = unbox_obj(other);
    uint32_t min_len = s1->len < s2->len ? s1->len : s2->len;
    int res = memcmp(s1->data, s2->data, min_len);
    if (res != 0) return box_bool(res < 0);
    return box_bool(s1->len < s2->len);
}

var String_le(var self, var other) {
    String *s1 = unbox_obj(self);
    String *s2 = unbox_obj(other);
    uint32_t min_len = s1->len < s2->len ? s1->len : s2->len;
    int res = memcmp(s1->data, s2->data, min_len);
    if (res != 0) return box_bool(res < 0);
    return box_bool(s1->len <= s2->len);
}

var String_len(var self) {
    String *s = unbox_obj(self);
    return box_int(s->len);
}

var String_str(var self) { return self; }

void String_show(var self) {
    String *s = unbox_obj(self);
    printf("%s", s->data);
}

methods (List) = {
    typeinfo(List),
    .copy = List_copy,
    .add  = List_add,
    .eq   = List_eq,
    .lt   = List_lt,
    .le   = List_le,
    .len  = List_len,
    .get  = List_get,
    .set  = List_set,
    .gc   = List_gc
};

var String_to_list(var self) {
    if (!is_string(self))
        panic(TypeError, "can only convert a string");
    String *s = unbox_obj(self);
    var result = List_new();
    const char *p = s->data;
    const char *end = s->data + s->len;
    while (p < end) {
        int char_len = 1;
        unsigned char c = (unsigned char)*p;
        if (c >= 0xF0 && c <= 0xF4 && p + 4 <= end) char_len = 4;
        else if (c >= 0xE0 && p + 3 <= end) char_len = 3;
        else if (c >= 0xC0 && p + 2 <= end) char_len = 2;
        List_append(result, String_new_len(p, char_len));
        p += char_len;
    }
    return result;
}

var String_split(var self, var separator) {
    if (!is_string(self))
        panic(TypeError, "can only split a string");
    if (!is_string(separator))
        panic(TypeError, "separator must be a string");
    String *sep = unbox_obj(separator);
    if (sep->len == 0) return String_to_list(self);
    String *s = unbox_obj(self);
    var result = List_new();
    const char *start = s->data;
    const char *end = s->data + s->len;
    if (s->len == 0) {
        List_append(result, String_new_len("", 0));
        return result;
    }
    while (start <= end) {
        const char *pos = strstr(start, sep->data);
        if (pos == NULL) {
            List_append(result, String_new_len(start, (uint32_t)(end - start)));
            break;
        }
        List_append(result, String_new_len(start, (uint32_t)(pos - start)));
        start = pos + sep->len;
        if (start == end) {
            List_append(result, String_new_len("", 0));
            break;
        }
    }
    return result;
}

var String_join(var separator, var list) {
    if (!is_string(separator))
        panic(TypeError, "separator must be a string");
    if (!is_list(list))
        panic(TypeError, "can only join a list");
    List *l = unbox_obj(list);
    if (l->len == 0) return String_new("");
    String *sep = unbox_obj(separator);
    size_t sep_len = sep->len;
    size_t total_len = 0;
    for (int32_t i = 0; i < l->len; i++) {
        var item = l->items[i];
        if (!is_string(item)) item = val_str(item);
        String *s = unbox_obj(item);
        total_len += s->len;
        if (i < l->len - 1) total_len += sep_len;
    }
    if (total_len > STRING_MAX_LEN)
        panic(ValueError, "string length exceeds 2GB (size: %zu)", total_len);
    String *res = raw_alloc_obj(sizeof(String) + total_len + 1, &String_VTable);
    res->len = total_len;
    char *p = res->data;
    for (int32_t i = 0; i < l->len; i++) {
        var item = l->items[i];
        if (!is_string(item)) item = val_str(item);
        String *s = unbox_obj(item);
        memcpy(p, s->data, s->len);
        p += s->len;
        if (i < l->len - 1 && sep_len > 0) {
            memcpy(p, sep->data, sep_len);
            p += sep_len;
        }
    }
    *p = '\0';
    res->hash = string_hash_fnv1a(res->data, res->len);
    return autorelease(box_obj(res));
}

var String_format(const char *fmt, ...) {
    errno = 0;
    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    if (len < 0) {
        if (errno == EILSEQ) {
            panic(ValueError, "illegal sequence");
        } else if (errno == EOVERFLOW) {
            panic(ValueError, "string length exceeds 2GB");
        } else if (errno == ENOMEM) {
            panic(RuntimeError, "out of memory");
        }
    }
    char *buf = npc_malloc(len + 1);
    va_start(args, fmt);
    vsnprintf(buf, len + 1, fmt, args);
    va_end(args);
    return String_new_len(buf, len);
}

var String_to_number(var self) {
    if (!is_string(self))
        panic(TypeError, "can only convert a string");
    String *s = unbox_obj(self);
    errno = 0;
    char *end;
    double d = strtod(s->data, &end);
    if (s->data == end || *end != '\0') {
        panic(ValueError, "invalid literal for number: \"%s\"", end);
    } else if (errno == ERANGE) {
        if (d == HUGE_VAL || d == -HUGE_VAL)
            panic(ValueError, "literal out of range: too big");
        else
            panic(ValueError, "literal out of range: too small");
    }
    if (d >= INT_MIN && d <= INT_MAX && d == (int32_t)d)
        return box_int((int32_t)d);
    return box_double(d);
}

#define LIST_MAX_LEN INT_MAX

var List_new_items(int32_t cnt, var *items) {
    List *l = raw_alloc_obj(sizeof(List), &List_VTable);
    if (cnt > LIST_MAX_LEN)
        panic(ValueError, "list length exceeds 2GB (size: %d)", cnt);
    l->len = cnt;
    l->cap = (cnt > LIST_MIN_CAP) ? cnt * 1.2f : LIST_MIN_CAP;
    l->items = npc_malloc(sizeof(var) * l->cap);
    if (cnt > 0 && items) memcpy(l->items, items, sizeof(var) * cnt);
    return autorelease(box_obj(l));
}

var List_copy(var self) {
    List *src = unbox_obj(self);
    List *dst = raw_alloc_obj(sizeof(List), &List_VTable);
    dst->len = src->len;
    dst->cap = src->cap;
    dst->items = npc_malloc(sizeof(var) * src->cap);
    if (src->len > 0) memcpy(dst->items, src->items, sizeof(var) * src->len);
    return autorelease(box_obj(dst));
}

void List_append(var self, var item) {
    if (!is_list(self))
        panic(TypeError, "List_append() expected a list, not %s", type_of(self));
    List *l = unbox_obj(self);
    if (l->len >= LIST_MAX_LEN)
        panic(ValueError, "list length exceeds 2GB (size: %d)", l->len + 1);
    if ((uint32_t)l->len >= l->cap) {
        l->cap *= 2;
        l->items = npc_realloc(l->items, sizeof(var) * l->cap);
    }
    l->items[l->len++] = item;
}

var List_pop(var self) {
    if (!is_list(self))
        panic(TypeError, "List_pop() expected a list, not %s", type_of(self));
    List *l = unbox_obj(self);
    if (l->len <= 0)
        panic(IndexError, "pop from empty list");
    return l->items[--l->len];
}

var List_find(var self, var value) {
    if (!is_list(self))
        panic(TypeError, "List_find() expected a list, not %s", type_of(self));
    List *l = unbox_obj(self);
    for (int32_t i = 0; i < l->len; i++) {
        if (is_true(val_eq(l->items[i], value))) {
            return box_int(i);
        }
    }
    return nil;
}

var List_insert(var self, var index, var value) {
    if (!is_list(self))
        panic(TypeError, "List_insert() expected a list, not %s", type_of(self));
    if (!is_int(index))
        panic(TypeError, "list index must be a integer, not %s", type_of(index));
    List *l = unbox_obj(self);
    int32_t i = unbox_int(index);
    if (i < 0) i += l->len;
    if (i < 0 || i > l->len) {
        panic(IndexError, "list index out of range");
    }
    if (l->len >= LIST_MAX_LEN)
        panic(ValueError, "list length exceeds 2GB (size: %d)", l->len + 1);
    if ((uint32_t)l->len >= l->cap) {
        l->cap *= 2;
        l->items = npc_realloc(l->items, sizeof(var) * l->cap);
    }
    if (i < l->len) {
        memmove(&l->items[i + 1], &l->items[i], (l->len - i) * sizeof(var));
    }
    l->len++;
    return (l->items[i] = value);
}

var List_remove(var self, var index) {
    if (!is_list(self))
        panic(TypeError, "List_remove() expected a list, not %s", type_of(self));
    if (!is_int(index))
        panic(TypeError, "list index must be a integer, not %s", type_of(index));
    List *l = unbox_obj(self);
    int32_t i = unbox_int(index);
    if (i < 0) i += l->len;
    if (i < 0 || i >= l->len)
        panic(IndexError, "list index out of range");
    var removed = l->items[i];
    memmove(&l->items[i], &l->items[i + 1], (l->len - i) * sizeof(var));
    l->len--;
    return removed;
}

var List_get(var self, var index) {
    if (!is_int(index))
        panic(TypeError, "list index must be a integer, not %s", type_of(index));
    List *l = unbox_obj(self);
    int32_t i = unbox_int(index);
    if (i < 0) i += l->len;
    if (i < 0 || i >= l->len)
        panic(IndexError, "list index out of range");
    return l->items[i];
}

var List_set(var self, var index, var value) {
    if (!is_int(index))
        panic(TypeError, "list index must be a integer, not %s", type_of(index));
    List *l = unbox_obj(self);
    int32_t i = unbox_int(index);
    if (i < 0) i += l->len;
    if (i < 0 || i >= l->len)
        panic(IndexError, "list index out of range");
    return (l->items[i] = value);
}

var List_add(var self, var other) {
    List *l1 = unbox_obj(self);
    List *l2 = unbox_obj(other);
    size_t len = l1->len + l2->len;
    if (len > LIST_MAX_LEN)
        panic(ValueError, "list length exceeds 2GB (size: %zu)", len);
    List *l = raw_alloc_obj(sizeof(List), &List_VTable);
    l->len = (int32_t)len;
    l->cap = (int32_t)(len * 1.2f);
    l->items = npc_malloc(sizeof(var) * l->cap);
    memcpy(l->items, l1->items, sizeof(var) * l1->len);
    memcpy(l->items + l1->len, l2->items, sizeof(var) * l2->len);
    return autorelease(box_obj(l));
}

var List_eq(var self, var other) {
    List *l1 = unbox_obj(self);
    List *l2 = unbox_obj(other);
    if (l1 == l2) return box_bool(true);
    if (l1->len != l2->len) return box_bool(false);
    for (int32_t i = 0; i < l1->len; i++) {
        var res = val_eq(l1->items[i], l2->items[i]);
        if (is_false(res)) return box_bool(false);
    }
    return box_bool(true);
}

var List_lt(var self, var other) {
    List *l1 = unbox_obj(self);
    List *l2 = unbox_obj(other);
    int32_t min_len = l1->len < l2->len ? l1->len : l2->len;
    for (int32_t i = 0; i < min_len; i++) {
        if (is_true(val_lt(l1->items[i], l2->items[i]))) return box_bool(true);
        if (is_true(val_gt(l1->items[i], l2->items[i]))) return box_bool(false);
    }
    return box_bool(l1->len < l2->len);
}

var List_le(var self, var other) {
    List *l1 = unbox_obj(self);
    List *l2 = unbox_obj(other);
    int32_t min_len = l1->len < l2->len ? l1->len : l2->len;
    for (int32_t i = 0; i < min_len; i++) {
        if (is_true(val_gt(l1->items[i], l2->items[i]))) return box_bool(false);
        if (is_true(val_lt(l1->items[i], l2->items[i]))) return box_bool(true);
    }
    return box_bool(l1->len < l2->len);
}

var List_len(var self) {
    List *l = unbox_obj(self);
    return box_int(l->len);
}

void List_gc(var self) {
    List *l = unbox_obj(self);
    free(l->items);
}

uint32_t val_hash(var v) {
    if (is_double(v)) return (uint32_t)(v.u ^ (v.u >> 32));
    if (is_int(v)) return (uint32_t)unbox_int(v) * 2654435761u;
    if (is_obj(v)) {
        void *obj = unbox_obj(v);
        Header *h = get_header(obj);
        if (h->vtable == &String_VTable) return ((String *)obj)->hash;
        return (uint32_t)((uintptr_t)obj >> 3);
    }
    return (uint32_t)v.u;
}

methods (Map) = {
    typeinfo(Map),
    .copy = Map_copy,
    .len  = Map_len,
    .get  = Map_get,
    .set  = Map_set,
    .gc   = Map_gc
};

#define MAP_MAX_LEN             INT_MAX
#define MAP_LOAD_FACTOR_PERCENT 75
#define MAP_TOMB_FACTOR_PERCENT 25

var Map_new() {
    Map *m = raw_alloc_obj(sizeof(Map), &Map_VTable);
    m->len = 0;
    m->used = 0;
    m->cap = MAP_MIN_CAP;
    m->entries = npc_malloc(sizeof(MapEntry) * m->cap);
    for (uint32_t i = 0; i < m->cap; i++) {
        m->entries[i].key = nil;
        m->entries[i].value = nil;
    }
    return autorelease(box_obj(m));
}

var Map_copy(var self) {
    Map *src = unbox_obj(self);
    Map *dst = raw_alloc_obj(sizeof(Map), &Map_VTable);
    dst->len = src->len;
    dst->cap = src->cap;
    dst->used = src->used;
    dst->entries = npc_malloc(sizeof(MapEntry) * src->cap);
    memcpy(dst->entries, src->entries, sizeof(var) * src->cap);
    return autorelease(box_obj(dst));
}

uint32_t map_find_slot(MapEntry *entries, uint32_t cap, var key, bool is_for_set, uint32_t *first_tombstone) {
    uint32_t idx = val_hash(key) % cap;
    if (first_tombstone) *first_tombstone = UINT_MAX;
    for (;;) {
        var k = entries[idx].key;
        var v = entries[idx].value;
        if (is_nil(k)) return idx;
        if (is_nil(v)) {
            if (is_for_set && first_tombstone && *first_tombstone == UINT_MAX)
                *first_tombstone = idx;
        } else if (is_true(val_eq(key, k))) return idx;
        idx = (idx + 1) % cap;
    }
}

void map_resize(Map *m, uint32_t new_cap) {
    MapEntry *old_entries = m->entries;
    uint32_t old_cap = m->cap;
    MapEntry *new_entries = npc_malloc(sizeof(MapEntry) * new_cap);
    for (uint32_t i = 0; i < new_cap; i++) {
        new_entries[i].key = nil;
        new_entries[i].value = nil;
    }
    uint32_t new_len = 0;
    for (uint32_t i = 0; i < old_cap; i++) {
        var k = old_entries[i].key;
        var v = old_entries[i].value;
        if (is_nil(k) || is_nil(v)) continue;
        uint32_t idx = val_hash(k) % new_cap;
        while (!is_nil(new_entries[idx].key)) idx = (idx + 1) % new_cap;
        new_entries[idx].key = k;
        new_entries[idx].value = v;
        new_len++;
    }
    m->entries = new_entries;
    m->cap = new_cap;
    m->len = new_len;
    m->used = new_len;
    free(old_entries);
}

var map_get_raw(var self, const char *data, uint32_t len, uint32_t hash) {
    Map *m = unbox_obj(self);
    uint32_t idx = hash % m->cap;
    while (!is_nil(m->entries[idx].key)) {
        String *k = unbox_obj(m->entries[idx].key);
        if ((uint32_t)k->len == len && memcmp(k->data, data, len) == 0)
            return m->entries[idx].value;
        idx = (idx + 1) % m->cap;
    }
    return nil;
}

var Map_get(var self, var key) {
    if (is_nil(key)) panic(ValueError, "map key cannot be nil");
    Map *m = unbox_obj(self);
    uint32_t idx = map_find_slot(m->entries, m->cap, key, false, NULL);
    if (is_nil(m->entries[idx].key)) return nil;
    return m->entries[idx].value;
}

var Map_set(var self, var key, var value) {
    if (is_nil(key)) panic(ValueError, "map key cannot be nil");
    Map *m = unbox_obj(self);
    uint32_t tomb_idx = UINT_MAX;
    uint32_t idx = map_find_slot(m->entries, m->cap, key, true, &tomb_idx);
    if (!is_nil(m->entries[idx].key)) {
        if (is_nil(value)) {
            if (!is_nil(m->entries[idx].value)) m->len--;
        } else {
            if (is_nil(m->entries[idx].value)) m->len++;
        }
        return (m->entries[idx].value = value);
    }
    if (is_nil(value)) return nil;
    if (m->used + 1 > MAP_MAX_LEN)
        panic(ValueError, "map used slots exceeds 2GB (size: %d)", m->used);
    bool should_expand = (uint32_t)m->used * 100 >= m->cap * MAP_LOAD_FACTOR_PERCENT;
    bool should_reclaim = (m->used > MAP_MIN_CAP) && (m->used * (100 - MAP_TOMB_FACTOR_PERCENT) >= m->len * 100);
    if (should_expand || should_reclaim) {
        uint32_t new_cap = should_expand ? m->cap * 2 : m->cap;
        map_resize(m, new_cap);
        idx = map_find_slot(m->entries, m->cap, key, false, NULL);
        tomb_idx = UINT_MAX;
    }
    if (tomb_idx != UINT_MAX) idx = tomb_idx;
    else m->used++;
    m->len++;
    m->entries[idx].key = key;
    return (m->entries[idx].value = value);
}

var Map_len(var self) {
    Map *m = unbox_obj(self);
    return box_int(m->len);
}

void Map_gc(var self) {
    Map *m = unbox_obj(self);
    free(m->entries);
}

static var global_intern_pool = nil;

var String_intern(const char *data, size_t len) {
    if (len > STRING_MAX_LEN)
        panic(ValueError, "string length exceeds 2GB (size: %zu)", len);
    if (is_nil(global_intern_pool))
        global_intern_pool = val_global(Map_new());
    uint32_t hash = string_hash_fnv1a(data, len);
    var existing = map_get_raw(global_intern_pool, data, len, hash);
    if (!is_nil(existing)) return existing;
    var s = val_global(String_new_len(data, len));
    Map_set(global_intern_pool, s, s);
    return s;
}

typedef struct json_ctx {
    const char *ptr;
    int         depth;
} json_ctx;

#define JSON_MAX_DEPTH 128

static inline void json_skip(json_ctx *ctx) {
    while (isspace((unsigned char)*ctx->ptr)) ctx->ptr++;
}

static var json_parse_value(json_ctx *ctx);

static var json_parse_number(json_ctx *ctx) {
    char *end;
    double d = strtod(ctx->ptr, &end);
    ctx->ptr = end;
    if (d >= INT_MIN && d <= INT_MAX && d == (int32_t)d)
        return box_int((int32_t)d);
    return box_double(d);
}

static int hex_to_int(char c) {
    if (isdigit(c)) return c - '0';
    if (islower(c)) return c - 'a' + 10;
    if (isupper(c)) return c - 'A' + 10;
    return -1;
}

static uint32_t parse_hex4(const char *p) {
    uint32_t val = 0;
    for (int i = 0; i < 4; i++) {
        int h = hex_to_int(p[i]);
        if (h == -1) return 0xFFFFFFFF;
        val = (val << 4) | (uint32_t)h;
    }
    return val;
}

static int encode_utf8(char *dest, uint32_t cp) {
    if (cp <= 0x7F) {
        dest[0] = (char)cp;
        return 1;
    } else if (cp <= 0x7FF) {
        dest[0] = (char)(0xC0 | ((cp >> 6) & 0x1F));
        dest[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    } else if (cp <= 0xFFFF) {
        dest[0] = (char)(0xE0 | ((cp >> 12) & 0x0F));
        dest[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        dest[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    } else if (cp <= 0x10FFFF) {
        dest[0] = (char)(0xF0 | ((cp >> 18) & 0x07));
        dest[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        dest[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        dest[3] = (char)(0x80 | (cp & 0x3F));
        return 4;
    }
    return 0;
}

static var json_parse_string(json_ctx *ctx) {
    ctx->ptr++;
    const char *p = ctx->ptr;
    size_t len = 0;
    for (; p && *p != '"'; p++, len++) if (*p == '\\') p++;
    if (len > STRING_MAX_LEN)
        panic(ValueError, "JSON: string length exceeds 2GB (size: %zu)", len);
    String *s = (String *)raw_alloc_obj(sizeof(String) + len + 1, &String_VTable);
    for (len = 0; *ctx->ptr != '"'; ctx->ptr++) {
        if (*ctx->ptr == '\\') {
            ctx->ptr++;
            switch (*ctx->ptr) {
                case '"': s->data[len++] = '"'; break;
                case '\\': s->data[len++] = '\\'; break;
                case '/': s->data[len++] = '/'; break;
                case 'b': s->data[len++] = '\b'; break;
                case 'f': s->data[len++] = '\f'; break;
                case 'n': s->data[len++] = '\n'; break;
                case 'r': s->data[len++] = '\r'; break;
                case 't': s->data[len++] = '\t'; break;
                case 'u': {
                        uint32_t cp = parse_hex4(ctx->ptr + 1);
                        if (cp == 0xFFFFFFFF) panic(ValueError, "JSON: invalid unicode escape");
                        ctx->ptr += 4;
                        len += encode_utf8(&s->data[len], cp);
                        break;
                    }
                default:
                    panic(ValueError, "JSON: invalid escape sequence '\\%c'", *ctx->ptr);
            }
        } else {
            if ((unsigned char)*ctx->ptr < 0x20)
                panic(ValueError, "JSON: invalid control character 0x%x", *ctx->ptr);
            s->data[len++] = *ctx->ptr;
        }
    }
    if (*ctx->ptr == '"') ctx->ptr++;
    else panic(ValueError, "JSON: missing '\"'");
    s->len = (int32_t)len;
    s->data[len] = '\0';
    s->hash = string_hash_fnv1a(s->data, len);
    return autorelease(box_obj(s));
}

static var json_parse_array(json_ctx *ctx) {
    var list = List_new();
    ctx->ptr++;
    json_skip(ctx);
    if (*ctx->ptr == ']') {
        ctx->ptr++;
        return list;
    }
    for (;;) {
        List_append(list, json_parse_value(ctx));
        json_skip(ctx);
        if (*ctx->ptr == ',') {
            ctx->ptr++;
            json_skip(ctx);
        } else break;
    }
    json_skip(ctx);
    if (*ctx->ptr == ']') ctx->ptr++;
    else panic(ValueError, "JSON: missing ']'");
    return list;
}

static var json_parse_object(json_ctx *ctx) {
    var map = Map_new();
    ctx->ptr++;
    json_skip(ctx);
    if (*ctx->ptr == '}') {
        ctx->ptr++;
        return map;
    }
    for (;;) {
        if (*ctx->ptr != '"') panic(ValueError, "JSON: key must be a string");
        var key = json_parse_string(ctx);
        json_skip(ctx);
        if (*ctx->ptr != ':') panic(ValueError, "JSON: expected ':'");
        else ctx->ptr++;
        var value = json_parse_value(ctx);
        Map_set(map, key, value);
        json_skip(ctx);
        if (*ctx->ptr == ',') {
            ctx->ptr++;
            json_skip(ctx);
        } else break;
    }
    json_skip(ctx);
    if (*ctx->ptr == '}') ctx->ptr++;
    else panic(ValueError, "JSON: missing '}'");
    return map;
}

static var json_parse_value(json_ctx *ctx) {
    if (ctx->depth > JSON_MAX_DEPTH)
        panic(ValueError, "JSON: nesting depth limit reached (max: %d)", JSON_MAX_DEPTH); 
    json_skip(ctx);
    char c = *ctx->ptr;
    if (c == '{') {
        ctx->depth++;
        var obj = json_parse_object(ctx);
        ctx->depth--;
        return obj;
    }
    if (c == '[') {
        ctx->depth++;
        var arr = json_parse_array(ctx);
        ctx->depth--;
        return arr;
    }
    if (c == '"') return json_parse_string(ctx);
    if (c == 't' && strncmp(ctx->ptr, "true", 4) == 0) {
        ctx->ptr += 4;
        return box_bool(true);
    }
    if (c == 'f' && strncmp(ctx->ptr, "false", 5) == 0) {
        ctx->ptr += 5;
        return box_bool(false);
    }
    if (c == 'n' && strncmp(ctx->ptr, "null", 4) == 0) {
        ctx->ptr += 4;
        return nil;
    }
    if (isdigit(c) || c  == '-') return json_parse_number(ctx);
    panic(ValueError, "JSON: unknown token at '%s'", ctx->ptr);
}

var Json_parse(const char *json) {
    json_ctx ctx = {.ptr = json};
    return json_parse_value(&ctx);
}

static size_t json_estimate_len(var v, int depth) {
    if (depth > JSON_MAX_DEPTH)
        panic(ValueError, "JSON: nesting depth limit reached (max: %d)", JSON_MAX_DEPTH); 
    if (is_nil(v)) return 4; // null
    if (is_bool(v)) return unbox_bool(v) ? 4 : 5; // true false
    if (is_int(v)) return snprintf(NULL, 0, "%d", unbox_int(v));
    if (is_double(v)) return snprintf(NULL, 0, "%.15g", unbox_double(v));
    if (is_obj(v)) {
        void *obj = unbox_obj(v);
        Header *h = get_header(obj);
        if (h->vtable == &String_VTable) {
            String *s = (String *)obj;
            size_t len = s->len + 2; // "..."
            for (int32_t i = 0; i < s->len; i++) {
                unsigned char c = s->data[i];
                if (strchr("\"\\/\b\f\n\r\t", c)) len++;
                else if (c < 0x20) len += 5;
            }
            return len;
        }
        if (h->vtable == &List_VTable) {
            List *l = (List *)obj;
            size_t len = 2; // []
            for (int32_t i = 0; i < l->len; i++) {
                len += json_estimate_len(l->items[i], depth + 1);
                if (i < l->len - 1) len += 1; // ,
            }
            return len;
        }
        if (h->vtable == &Map_VTable) {
            Map *m = (Map *)obj;
            size_t len = 2; // {}
            uint32_t printed_cnt = 0;
            for (uint32_t i = 0; i < m->cap; i++) {
                var key = m->entries[i].key;
                var value = m->entries[i].value;
                if (is_nil(key)) continue;
                if (printed_cnt++ > 0) len++; // ,
                len += json_estimate_len(key, depth + 1);
                len++; // :
                len += json_estimate_len(value, depth + 1);
            }
            return len;
        }
    }
    panic(ValueError, "JSON: unknown type");
}

static void json_serialize_to(char **p, var v, int depth) {
    if (depth > JSON_MAX_DEPTH)
        panic(ValueError, "JSON: nesting depth limit reached (max: %d)", JSON_MAX_DEPTH); 
    if (is_nil(v)) {
        memcpy(*p, "null", 4);
        *p += 4;
    } else if (is_bool(v)) {
        bool b = unbox_bool(v);
        int len = b ? 4 : 5;
        memcpy(*p, b ? "true" : "false", len);
        *p += len;
    } else if (is_int(v)) {
        *p += sprintf(*p, "%d", unbox_int(v));
    } else if (is_double(v)) {
        *p += sprintf(*p, "%.15g", unbox_double(v));
    } else if (is_obj(v)) {
        void *obj = unbox_obj(v);
        Header *h = get_header(obj);
        if (h->vtable == &String_VTable) {
            String *s = (String *)obj;
            **p = '\"'; (*p)++;
            for (int32_t i = 0; i < s->len; i++) {
                unsigned char c = s->data[i];
                switch (c) {
                    case '\"': memcpy(*p, "\\\"", 2); *p += 2; break;
                    case '\\': memcpy(*p, "\\\\", 2); *p += 2; break;
                    case '/' : memcpy(*p, "\\/", 2); *p += 2; break;
                    case '\b': memcpy(*p, "\\b", 2); *p += 2; break;
                    case '\f': memcpy(*p, "\\f", 2); *p += 2; break;
                    case '\n': memcpy(*p, "\\n", 2); *p += 2; break;
                    case '\r': memcpy(*p, "\\r", 2); *p += 2; break;
                    case '\t': memcpy(*p, "\\t", 2); *p += 2; break;
                    default:
                        if (c < 0x20) *p += sprintf(*p, "\\u%04x", c);
                        else { **p = c; (*p)++; }
                        break;
                }
            }
            **p = '\"'; (*p)++;
        } else if (h->vtable == &List_VTable) {
            List *l = (List *)obj;
            **p = '['; (*p)++;
            for (int32_t i = 0; i < l->len; i++) {
                json_serialize_to(p, l->items[i], depth + 1);
                if (i < l->len - 1) { **p = ','; (*p)++; }
            }
            **p = ']'; (*p)++;
        } else if (h->vtable == &Map_VTable) {
            Map *m = (Map *)obj;
            **p = '{'; (*p)++;
            uint32_t printed_cnt = 0;
            for (uint32_t i = 0; i < m->cap; i++) {
                var key = m->entries[i].key;
                var value = m->entries[i].value;
                if (is_nil(key)) continue;
                if (printed_cnt++ > 0) { **p = ','; (*p)++; }
                json_serialize_to(p, key, depth + 1);
                **p = ':'; (*p)++;
                json_serialize_to(p, value, depth + 1);
            }
            **p = '}'; (*p)++;
        }
    }
}

var Json_stringify(var v) {
    size_t total_len = json_estimate_len(v, 0);
    if (total_len > STRING_MAX_LEN)
        panic(ValueError, "JSON: length exceeds 2GB (size: %zu)", total_len);
    String *res = raw_alloc_obj(sizeof(String) + total_len + 1, &String_VTable);
    res->len = (int32_t)total_len;
    char *p = res->data;
    json_serialize_to(&p, v, 0);
    *p = '\0';
    res->hash = string_hash_fnv1a(res->data, res->len);
    return autorelease(box_obj(res));
}

#endif // NPC_IMPLEMENTATION

#endif // NOPYC_H_
