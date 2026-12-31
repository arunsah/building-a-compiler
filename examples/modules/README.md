# One program, several files

Run these entry points from the repository root. Each returns 42. The other files are imported by these programs and need no main of their own.

```sh
./ava show names examples/modules/aliases.ava
./ava show calls examples/modules/aliases.ava
./ava show ir examples/modules/aliases.ava
./ava eval examples/modules/aliases.ava
```

| Entry point | What to look for |
|---|---|
| [main.ava](main.ava) | The default factor comes from the private scale in math.ava. The caller has its own scale. |
| [namespace.ava](namespace.ava) | The filename supplies the namespace. |
| [selected.ava](selected.ava) | A selected function has a local alias. The selector list permits a trailing comma. |
| [wildcard.ava](wildcard.ava) | The star imports public names. The private scale stays in its defining module. |
| [shadow.ava](shadow.ava) | A local binding shadows the namespace after its initializer. |
| [qualified.ava](qualified.ava) | A public namespace in facade.ava allows a chain of qualified names. |
| [aliases.ava](aliases.ava) | A direct call and a call through api.ava share one function body. |
| [mixed.ava](mixed.ava) | The first call runs during compilation. One call remains. |
| [constants.ava](constants.ava) | Both calls run during compilation. Inspect show bytes to see which bodies remain. |
| [diamond/main.ava](diamond/main.ava) | Two import paths reach one module. Compare shared and common in show names. |
| [trace/main.ava](trace/main.ava) | Three files contribute to one call chain. Try the experiments below. |

## Experiments

Use a scratch copy of this folder. Restore it after each experiment.

- Change calculate(1) to calculate(0) in trace/main.ava. Run it and compare the failing division with the two caller notes. Then change let to const and try building it.
- In api.ava, replace affine with scale. The checker identifies the private declaration. Remove pub from the original import to see how that affects aliases.ava.
- In math.ava, change return 2 to return 2 / 0. Check default evaluation with ./ava eval, even when you supply factor explicitly.
- In aliases.ava, add a second import binding the name m. Check both binding locations. Try a fresh alias instead.
- At the beginning of diamond/shared.ava, add `import "./left.ava"`. Compare the cycle with the original shared dependency.
- In diamond/right.ava, misspell shared.ava. The error points to the importing file. For a working-directory experiment, run `../ava eval modules/diamond/main.ava` from examples/.
