<!-- ava:guide begin -->
# Local copy

| [Area](#area) |
| --- |

## Area

<!-- ava: eval id=shape/area -->
```ava
fn main() -> i32 { 6 * 7 }
```

**Return value**

```text
42
```

<!-- ava: reject id=let/change at=3:5 -->
```ava
fn main() {
    let n = 41
    n += 1
}
```

**Diagnostic**

```text
cannot assign to immutable binding 'n'
```

<!-- ava: illustration id=demo/only -->
```ava
// This fragment is intentionally incomplete.
fn start(
```

````markdown
<!-- ava: run id=skip/nested -->
```ava
not a program
```
`````
<!-- ava:guide end -->
