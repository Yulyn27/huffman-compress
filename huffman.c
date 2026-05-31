#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>

#define MAX_CHAR 256
#define BUF_SIZE 4096

typedef struct HuffNode {
    unsigned char ch;
    unsigned int freq;
    struct HuffNode *left, *right;
} HuffNode;

typedef struct {
    unsigned char code[256];
    int len;
} CodeTable;

HuffNode* node_pool[MAX_CHAR];
CodeTable code_table[MAX_CHAR];
int node_count = 0;

// ===== 函数前置声明 =====
void test_perf(const char* file);
void help();
void compress_multi(int cnt, char** files, const char* out);
void decompress_multi(const char* arc, const char* user_prefix);
int compress_file(const char* src, const char* dst);
int decompress_file(const char* src, const char* dst);

void swap(HuffNode** a, HuffNode** b) {
    HuffNode* t = *a;
    *a = *b;
    *b = t;
}

void min_heapify(HuffNode** arr, int n, int i) {
    int min = i;
    int l = 2 * i + 1;
    int r = 2 * i + 2;
    if (l < n && arr[l]->freq < arr[min]->freq) min = l;
    if (r < n && arr[r]->freq < arr[min]->freq) min = r;
    if (min != i) {
        swap(&arr[i], &arr[min]);
        min_heapify(arr, n, min);
    }
}

HuffNode* create_node(unsigned char ch, unsigned int freq) {
    HuffNode* node = (HuffNode*)malloc(sizeof(HuffNode));
    node->ch = ch;
    node->freq = freq;
    node->left = node->right = NULL;
    return node;
}

void build_heap(HuffNode** arr, int n) {
    for (int i = n / 2 - 1; i >= 0; i--)
        min_heapify(arr, n, i);
}

HuffNode* extract_min(HuffNode** arr, int* n) {
    HuffNode* min = arr[0];
    arr[0] = arr[--(*n)];
    min_heapify(arr, *n, 0);
    return min;
}

HuffNode* build_huff_tree(unsigned int freq[]) {
    int n = 0;
    memset(node_pool, 0, sizeof(node_pool));
    for (int i = 0; i < MAX_CHAR; i++) {
        if (freq[i] > 0)
            node_pool[n++] = create_node(i, freq[i]);
    }
    if (n <= 1) return node_pool[0];
    build_heap(node_pool, n);
    while (n > 1) {
        HuffNode* l = extract_min(node_pool, &n);
        HuffNode* r = extract_min(node_pool, &n);
        HuffNode* p = create_node(0, l->freq + r->freq);
        p->left = l;
        p->right = r;
        node_pool[n++] = p;
        build_heap(node_pool, n);
    }
    return node_pool[0];
}

void gen_code(HuffNode* root, unsigned char code[], int len) {
    if (!root) return;
    if (!root->left && !root->right) {
        memcpy(code_table[root->ch].code, code, len);
        code_table[root->ch].len = len;
        return;
    }
    code[len] = 0;
    gen_code(root->left, code, len + 1);
    code[len] = 1;
    gen_code(root->right, code, len + 1);
}

// 修改压缩函数，保存原始字符数
int compress_file(const char* src, const char* dst) {
    FILE* fin = fopen(src, "rb");
    if (!fin) {
        printf("无法打开源文件: %s\n", src);
        return -1;
    }
    FILE* fout = fopen(dst, "wb");
    if (!fout) {
        printf("无法创建压缩文件: %s\n", dst);
        fclose(fin);
        return -2;
    }

    unsigned int freq[MAX_CHAR] = {0};
    unsigned char buf[BUF_SIZE];
    size_t r;
    long total_chars = 0;  // 记录原始文件总字符数

    while ((r = fread(buf, 1, BUF_SIZE, fin)) > 0) {
        for (size_t i = 0; i < r; i++) freq[buf[i]]++;
        total_chars += r;
    }

    HuffNode* root = build_huff_tree(freq);
    unsigned char code[256] = {0};
    memset(code_table, 0, sizeof(code_table));
    if (root) gen_code(root, code, 0);

    // 写入频率表
    fwrite(freq, sizeof(unsigned int), MAX_CHAR, fout);
    // 写入原始文件总字符数
    fwrite(&total_chars, sizeof(long), 1, fout);

    fseek(fin, 0, SEEK_SET);
    unsigned char out = 0;
    int bits = 0;
    while ((r = fread(buf, 1, BUF_SIZE, fin)) > 0) {
        for (size_t i = 0; i < r; i++) {
            unsigned char c = buf[i];
            for (int j = 0; j < code_table[c].len; j++) {
                out = (out << 1) | code_table[c].code[j];
                bits++;
                if (bits == 8) {
                    fputc(out, fout);
                    out = 0;
                    bits = 0;
                }
            }
        }
    }
    if (bits > 0) {
        out <<= (8 - bits);
        fputc(out, fout);
    }

    fclose(fin);
    fclose(fout);
    printf("压缩完成：%s -> %s (原始 %ld 字符)\n", src, dst, total_chars);
    return 0;
}

// 修改解压函数，根据原始字符数停止
int decompress_file(const char* src, const char* dst) {
    FILE* fin = fopen(src, "rb");
    if (!fin) {
        printf("无法打开压缩文件: %s\n", src);
        return -1;
    }
    FILE* fout = fopen(dst, "wb");
    if (!fout) {
        printf("无法创建解压文件：%s\n", dst);
        fclose(fin);
        return -2;
    }

    unsigned int freq[MAX_CHAR] = {0};
    if (fread(freq, sizeof(unsigned int), MAX_CHAR, fin) != MAX_CHAR) {
        printf("读取频率表失败\n");
        fclose(fin);
        fclose(fout);
        return -3;
    }
    
    long total_chars = 0;
    if (fread(&total_chars, sizeof(long), 1, fin) != 1) {
        printf("读取原始字符数失败\n");
        fclose(fin);
        fclose(fout);
        return -4;
    }
    
    HuffNode* root = build_huff_tree(freq);
    if (!root) {
        fclose(fin); 
        fclose(fout);
        return 0;
    }

    HuffNode* p = root;
    int c, bit;
    long decoded_chars = 0;
    
    while ((c = fgetc(fin)) != EOF && decoded_chars < total_chars) {
        for (int i = 7; i >= 0 && decoded_chars < total_chars; i--) {
            bit = (c >> i) & 1;
            p = bit ? p->right : p->left;
            if (!p->left && !p->right) {
                fputc(p->ch, fout);
                p = root;
                decoded_chars++;
            }
        }
    }

    fclose(fin);
    fclose(fout);
    printf("解压完成：%s -> %s (解压 %ld 字符)\n", src, dst, decoded_chars);
    return 0;
}

// 同样修改从内存解压的函数
int decompress_from_memory(const unsigned char* data, long data_size, const char* dst) {
    FILE* tmp = tmpfile();
    if (!tmp) {
        printf("无法创建临时文件\n");
        return -1;
    }
    
    fwrite(data, 1, data_size, tmp);
    fseek(tmp, 0, SEEK_SET);
    
    FILE* fout = fopen(dst, "wb");
    if (!fout) {
        fclose(tmp);
        return -1;
    }
    
    unsigned int freq[MAX_CHAR] = {0};
    if (fread(freq, sizeof(unsigned int), MAX_CHAR, tmp) != MAX_CHAR) {
        fclose(tmp);
        fclose(fout);
        return -1;
    }
    
    long total_chars = 0;
    if (fread(&total_chars, sizeof(long), 1, tmp) != 1) {
        fclose(tmp);
        fclose(fout);
        return -1;
    }
    
    HuffNode* root = build_huff_tree(freq);
    if (!root) {
        fclose(tmp);
        fclose(fout);
        return 0;
    }
    
    HuffNode* p = root;
    int c, bit;
    long decoded_chars = 0;
    
    while ((c = fgetc(tmp)) != EOF && decoded_chars < total_chars) {
        for (int i = 7; i >= 0 && decoded_chars < total_chars; i--) {
            bit = (c >> i) & 1;
            p = bit ? p->right : p->left;
            if (!p->left && !p->right) {
                fputc(p->ch, fout);
                p = root;
                decoded_chars++;
            }
        }
    }
    
    fclose(tmp);
    fclose(fout);
    return 0;
}

// 修改多文件压缩，使用新的 compress_file
void compress_multi(int cnt, char** files, const char* out) {
    FILE* f = fopen(out, "wb");
    if (!f) {
        printf("无法创建多文件压缩包: %s\n", out);
        return;
    }
    
    fwrite(&cnt, sizeof(int), 1, f);
    
    for (int i = 0; i < cnt; i++) {
        char name[256] = {0};
        strncpy(name, files[i], 255);
        fwrite(name, 256, 1, f);

        // 压缩单个文件到临时文件
        char tmp_name[64];
        sprintf(tmp_name, "~tmp_%d.huf", i);
        if (compress_file(files[i], tmp_name) != 0) {
            printf("压缩文件 %s 失败\n", files[i]);
            fclose(f);
            return;
        }

        // 读取临时文件大小
        FILE* r = fopen(tmp_name, "rb");
        if (!r) {
            printf("无法打开临时文件 %s\n", tmp_name);
            fclose(f);
            return;
        }
        
        fseek(r, 0, SEEK_END);
        long comp_size = ftell(r);
        fseek(r, 0, SEEK_SET);

        // 写入压缩数据大小
        fwrite(&comp_size, sizeof(long), 1, f);

        // 写入压缩数据
        unsigned char buf[BUF_SIZE];
        size_t rd;
        while ((rd = fread(buf, 1, BUF_SIZE, r)) > 0) {
            if (fwrite(buf, 1, rd, f) != rd) {
                printf("写入压缩包失败\n");
                fclose(r);
                fclose(f);
                remove(tmp_name);
                return;
            }
        }

        fclose(r);
        remove(tmp_name);
        printf("已添加文件: %s (压缩后 %ld 字节)\n", name, comp_size);
    }
    
    fclose(f);
    printf("✅ 多文件压缩完成：%s (共 %d 个文件)\n", out, cnt);
}

// 修改多文件解压
void decompress_multi(const char* arc, const char* user_prefix) {
    FILE* f = fopen(arc, "rb");
    if (!f) {
        printf("无法打开压缩包: %s\n", arc);
        return;
    }
    
    int cnt;
    if (fread(&cnt, sizeof(int), 1, f) != 1) {
        printf("读取文件数量失败\n");
        fclose(f);
        return;
    }
    
    printf("开始解压 %d 个文件...\n", cnt);
    
    for (int i = 0; i < cnt; i++) {
        char name[256] = {0};
        if (fread(name, 256, 1, f) != 1) {
            printf("读取文件名失败\n");
            break;
        }
        
        long sz;
        if (fread(&sz, sizeof(long), 1, f) != 1) {
            printf("读取文件大小失败\n");
            break;
        }
        
        // 读取压缩数据
        unsigned char* comp_data = (unsigned char*)malloc(sz);
        if (!comp_data) {
            printf("内存分配失败\n");
            break;
        }
        
        size_t bytes_read = fread(comp_data, 1, sz, f);
        if (bytes_read != sz) {
            printf("读取压缩数据失败 (期望 %ld, 实际 %zu)\n", sz, bytes_read);
            free(comp_data);
            break;
        }
        
        // 构造输出文件名
        char new_name[512];
        const char* ext = strrchr(name, '.');
        
        if (user_prefix != NULL && strlen(user_prefix) > 0) {
            if (ext) {
                sprintf(new_name, "%s_%d%s", user_prefix, i + 1, ext);
            } else {
                sprintf(new_name, "%s_%d", user_prefix, i + 1);
            }
        } else {
            // 如果原文件名已存在，添加后缀避免覆盖
            FILE* check = fopen(name, "rb");
            if (check) {
                fclose(check);
                if (ext) {
                    sprintf(new_name, "%s_解压副本_%d%s", name, i + 1, ext);
                } else {
                    sprintf(new_name, "%s_解压副本_%d", name, i + 1);
                }
            } else {
                strcpy(new_name, name);
            }
        }
        
        // 使用新的解压函数（支持从内存解压）
        char tmp_name[64];
        sprintf(tmp_name, "~tmp_decomp_%d.huf", i);
        FILE* tmp = fopen(tmp_name, "wb");
        if (tmp) {
            fwrite(comp_data, 1, sz, tmp);
            fclose(tmp);
            decompress_file(tmp_name, new_name);
            remove(tmp_name);
        } else {
            printf("创建临时文件失败\n");
        }
        
        free(comp_data);
        printf("已解压: %s -> %s (%ld 字节压缩数据)\n", name, new_name, sz);
    }
    
    fclose(f);
    printf("✅ 多文件批量解压完成！共处理 %d 个文件\n", cnt);
}
// 性能测试函数
void test_perf(const char* file) {
    clock_t s, e;
    s = clock();
    compress_file(file, "test.huf");
    e = clock();
    double ct = (double)(e - s) / CLOCKS_PER_SEC;

    s = clock();
    decompress_file("test.huf", "test_out.bin");
    e = clock();
    double dt = (double)(e - s) / CLOCKS_PER_SEC;

    FILE* f1 = fopen(file, "rb");
    fseek(f1, 0, SEEK_END);
    long o_size = ftell(f1);
    fclose(f1);

    FILE* f2 = fopen("test.huf", "rb");
    fseek(f2, 0, SEEK_END);
    long c_size = ftell(f2);
    fclose(f2);

    double ratio = o_size == 0 ? 0 : (double)c_size / o_size * 100;

    printf("\n==== 性能测试 ====\n");
    printf("原始大小：%ld 字节\n", o_size);
    printf("压缩大小：%ld 字节\n", c_size);
    printf("压缩比：%.2f%%\n", ratio);
    printf("压缩耗时：%.4fs\n", ct);
    printf("解压耗时：%.4fs\n", dt);

    remove("test.huf");
    remove("test_out.bin");
}

void help() {
    printf("========== 霍夫曼压缩工具 ==========\n");
    printf("用法:\n");
    printf("  c 源文件 输出文件              单文件压缩\n");
    printf("  d 压缩文件 输出文件            单文件解压\n");
    printf("  cm 包名 文件1 文件2...         多文件压缩到包\n");
    printf("  dm 包名 [自定义前缀]           从包解压所有文件\n");
    printf("  test 文件名                    性能测试\n");
    printf("示例:\n");
    printf("  huffman c input.txt output.huf\n");
    printf("  huffman d output.huf output.txt\n");
    printf("  huffman cm archive.huf a.txt b.txt c.txt\n");
    printf("  huffman dm archive.huf\n");
    printf("  huffman dm archive.huf myfile\n");
    printf("====================================\n");
}

int main(int argc, char* argv[]) {
    SetConsoleOutputCP(65001);
    if (argc < 2) {
        help();
        system("pause");
        return 0;
    }

    if (strcmp(argv[1], "c") == 0 && argc == 4) {
        compress_file(argv[2], argv[3]);
    }
    else if (strcmp(argv[1], "d") == 0 && argc == 4) {
        decompress_file(argv[2], argv[3]);
    }
    else if (strcmp(argv[1], "cm") == 0 && argc >= 4) {
        compress_multi(argc - 3, argv + 3, argv[2]);
    }
    else if (strcmp(argv[1], "dm") == 0 && argc >= 3) {
        const char* prefix = NULL;
        if (argc == 4) prefix = argv[3];
        decompress_multi(argv[2], prefix);
    }
    else if (strcmp(argv[1], "test") == 0 && argc == 3) {
        test_perf(argv[2]);
    }
    else {
        help();
    }

    system("pause");
    return 0;
}