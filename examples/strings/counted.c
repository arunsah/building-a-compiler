// A length-delimited input. Byte 1 does not terminate it.
int counted(const unsigned char *data, __SIZE_TYPE__ count) {
    if (!data || count != 3) return -1;
    return data[0] == 'A' && data[1] == 0 && data[2] == 'B' ? 42 : -2;
}
