## EEMBC

| Тест | Без профилировщика, среднее, мс | С профилировщиком, среднее, мс | Изменение времени, % |
|---|---:|---:|---:|
| Chess | 3378,8 | 2798,0 | −17,19 |
| Cryptography | 2419,0 | 2121,8 | −12,29 |
| kXML | 657,0 | 664,8 | +1,19 |
| Parallel | 502,0 | 481,8 | −4,02 |
| PNG Decoding | 2144,6 | 1678,6 | −21,73 |
| Regular Expressions | 599,6 | 612,4 | +2,13 |
| `GRAND TOTAL` (сумма всех замеров), мс | 48505 | 41787 | −13,85 |

## Cangjie Benchmarks

Источник: `cangjie-benchmarks/result`. Для каждого сценария выполнено пять пар отдельных запусков: сначала без профилировщика, затем с ним. Для `kmeans` взято полное время внутри `main`, включая подготовку и валидацию всех 210 итераций. Изменение рассчитано относительно среднего времени без профилировщика.

| Тест | Запусков на режим | Без профилировщика, среднее, мс | С профилировщиком, среднее, мс | Изменение времени, % |
|---|---:|---:|---:|---:|
| `complex/json` | 5 | 3942,2 | 3734,4 | −5,27 |
| `complex/tracer-records` | 5 | 4042,6 | 4448,0 | +10,03 |
| `complex/cd` | 5 | 4143,4 | 4197,8 | +1,31 |
| `complex/tracer` | 5 | 3925,4 | 4088,2 | +4,15 |
| `renaissance/kmeans` (record) | 5 | 4473,4 | 3939,6 | −11,93 |
| `renaissance/kmeans` (class) | 5 | 4236,6 | 3745,2 | −11,60 |
| `matrix` (record) | 5 | 4078,2 | 3873,2 | −5,03 |
| `matrix` (class) | 5 | 3789,2 | 3764,4 | −0,65 |
| `small/array2` | 5 | 3918,6 | 3922,8 | +0,11 |
| `small/tuple` | 5 | 3056,6 | 3035,2 | −0,70 |
| `small/hashmap` | 5 | 4021,0 | 3877,6 | −3,57 |
| `small/array1` | 5 | 3814,6 | 3585,6 | −6,00 |

## Сравнение с ручным инлайном

Изменение времени указано относительно `regular`.

### Recursive tree

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 8199,8 | 106711 | 0,00 |
| `manual inlined` | 6803,1 | 106847 | −17,03 |
| `with-inliner-with-promotion` | 7332,4 | 106711 | −10,58 |
| `with-inliner-no-promotion` | 7361,2 | 106711 | −10,49 |

### Arrays

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 4582,8 | 110727 | 0,00 |
| `manual abs-inlined` | 4406,2 | 110691 | −3,85 |
| `manual abs-compute-inlined` | 4436,7 | 110515 | −3,19 |
| `with-inliner-with-promotion` | 4392,7 | 110727 | −4,15 |
| `with-inliner-no-promotion` | 4396,7 | 110727 | −4,22 |

### Large method: complex fast path

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 9446,7 | 109595 | 0,00 |
| `manual inlined without specialization` | 9662,1 | 109579 | +2,28 |
| `manual inlined with specialization` | 9684,9 | 108811 | +2,52 |
| `with-inliner-with-promotion` | 9419,0 | 109595 | −0,29 |
| `with-inliner-no-promotion` | 9444,6 | 109595 | −0,19 |

### Large method: simple fast path

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 4793,1 | 109123 | 0,00 |
| `manual inlined without specialization` | 4871,1 | 109079 | +1,63 |
| `manual inlined with specialization` | 4794,7 | 108627 | +0,03 |
| `with-inliner-with-promotion` | 4779,4 | 109123 | −0,29 |
| `with-inliner-no-promotion` | 4791,6 | 109123 | +0,04 |

### Nonvolatile registers

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 4373,6 | 105735 | 0,00 |
| `manual inlined` | 3836,8 | 105623 | −12,27 |
| `with-inliner-with-promotion` | 3905,0 | 105735 | −10,71 |
| `with-inliner-no-promotion` | 4236,7 | 105735 | −3,41 |

### Max nonvolatile registers

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 4998,6 | 106195 | 0,00 |
| `manual inlined` | 4817,9 | 106091 | −3,62 |
| `with-inliner-with-promotion` | 4744,0 | 106195 | −5,09 |
| `with-inliner-no-promotion` | 5120,2 | 106195 | +1,45 |
