## Three loops

Energetic Z gives you a counted loop, a conditional loop, and iteration over a range or list.

### REPEAT ... TIMES

```ez
REPEAT 3 TIMES
  SHOW "again";
END;
```

```console
again
again
again
```

### WHILE

`WHILE` runs while its condition is `YES`. There is no `BREAK` or `CONTINUE`; structure the condition to do the work.

```ez
SET count TO 3;

WHILE count > 0
  SHOW count;
  SET count TO count - 1;
END;

SHOW "liftoff";
```

```console
3
2
1
liftoff
```

### FOR EACH ... FROM ... TO ...

Both ends of a range are inclusive:

```ez
FOR EACH i FROM 1 TO 5
  SHOW i;
END;
```

```console
1
2
3
4
5
```

### FOR EACH ... IN ...

Use `IN` to walk a list:

```ez
SET names TO ["Ada", "Grace", "Linus"];

FOR EACH name IN names
  SHOW "Hello, " + name + "!";
END;
```

You will use this constantly once lists arrive in lesson 8.

## Nesting

Loops nest cleanly:

```ez
FOR EACH row FROM 1 TO 3
  FOR EACH col FROM 1 TO 3
    SHOW row, col;
  END;
END;
```

Each loop body is a block. A variable first created inside the body is not visible after the loop:

```ez
WHILE NO
  SET hidden TO 1;
END;

SHOW hidden;      -- compile error
```

## FizzBuzz

Here is the classic, written with the only branching statement the language has:

```ez
FOR EACH i FROM 1 TO 15
  WHEN i MOD 15 = 0 THEN
    SHOW "FizzBuzz";
  OTHERWISE
    WHEN i MOD 3 = 0 THEN
      SHOW "Fizz";
    OTHERWISE
      WHEN i MOD 5 = 0 THEN
        SHOW "Buzz";
      OTHERWISE
        SHOW i;
      END;
    END;
  END;
END;
```

```console
1
2
Fizz
4
Buzz
Fizz
7
8
Fizz
Buzz
11
Fizz
13
14
FizzBuzz
```

> **Try it:** use a `WHILE` loop to add the numbers from 1 to 100 and print the total. The answer should be `5050`.
