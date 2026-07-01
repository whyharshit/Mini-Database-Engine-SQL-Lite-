-- demo.sql - A quick tour of the Mini Database Engine.
-- Run with:  make demo      (or)   .\build.ps1 -Demo

CREATE TABLE users (
    id    INT PRIMARY KEY,
    name  TEXT(32),
    age   INT,
    city  TEXT(24)
);

INSERT INTO users VALUES (1, 'Alice',   30, 'London');
INSERT INTO users VALUES (2, 'Bob',     25, 'Paris');
INSERT INTO users VALUES (3, 'Charlie', 35, 'Berlin');
INSERT INTO users VALUES (4, 'Diana',   28, 'London');
INSERT INTO users (id, name, age) VALUES (5, 'Eve', 41);

-- Full scan.
SELECT * FROM users;

-- Primary-key equality: served by the B+ tree index (note "[index lookup]").
SELECT id, name, city FROM users WHERE id = 3;

-- Non-key predicate: table scan with an AND of conditions.
SELECT name, age FROM users WHERE age > 27 AND city = 'London';

-- Update, then verify persistence of the change.
UPDATE users SET city = 'Rome', age = 31 WHERE id = 1;
SELECT * FROM users WHERE id = 1;

-- Delete and re-scan.
DELETE FROM users WHERE age > 40;
SELECT id, name, age FROM users;

.schema users
.tables
