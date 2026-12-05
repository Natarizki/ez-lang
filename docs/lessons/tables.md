## Tables live at the top level

A table is a fixed set of typed columns. Declare one with `CREATE TABLE`:

```ez
CREATE TABLE people (name TEXT, age INTEGER, city TEXT);
```

Column types are the usual scalars: `INTEGER`, `DECIMAL`, `TEXT` and `YESNO`.

Insert rows with `INSERT INTO ... VALUES (...)`:

```ez
INSERT INTO people VALUES ("Ada", 36, "London");
INSERT INTO people VALUES ("Bob", 25, "Paris");
INSERT INTO people VALUES ("Cara", 41, "London");
```

`INSERT` checks both the number of values and their types at compile time. A text value in the `age` column will not reach the runtime.

## SELECT

The simple form prints a header and one row per line:

```ez
SELECT * FROM people;
```

```console
name | age | city
Ada | 36 | London
Bob | 25 | Paris
Cara | 41 | London
```

Choose columns:

```ez
SELECT name, age FROM people;
```

```console
name | age
Ada | 36
Bob | 25
Cara | 41
```

## WHERE, ORDER BY and LIMIT

Filter with a `YESNO` expression:

```ez
SELECT name, age FROM people WHERE age >= 30;
```

```console
name | age
Ada | 36
Cara | 41
```

Sort by a column, ascending by default:

```ez
SELECT name FROM people ORDER BY name;
```

```console
name
Ada
Bob
Cara
```

Use `DESC` for the other direction, and `LIMIT` to keep the first rows after filtering and sorting:

```ez
SELECT name, age FROM people
WHERE city = "London"
ORDER BY age DESC
LIMIT 2;
```

```console
name | age
Cara | 41
Ada | 36
```

## Counting

`COUNT(*)` prints a single number:

```ez
SELECT COUNT(*) FROM people;                       -- 3
SELECT COUNT(*) FROM people WHERE city = "London"; -- 2
```

`SELECT` prints; it does not produce a value you can assign. The current table engine covers `CREATE TABLE`, `INSERT` and `SELECT`. There is no `UPDATE` or `DELETE` yet.

> **Try it:** add a `score DECIMAL` column, insert four rows, and print the top two scores with `ORDER BY score DESC LIMIT 2`.
