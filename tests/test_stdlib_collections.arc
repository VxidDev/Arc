import "@stdlib/testing.arc"
import "@stdlib/collections.arc"
import "@stdlib/functional.arc"
import "@stdlib/random.arc"

fn double_it(n) then return n * 2 end
fn positive(n) then return n > 0 end
fn add_values(a, b) then return a + b end
fn bad_slice() then return substring("x", -1, 1) end

assert_raises(bad_slice, "bad bounds")
assert_true(join([], "-") == "", "empty join")
assert_true(join(["a", "b"], "::") == "a::b", "join")
assert_true(upper(trim(" aBc\n")) == "ABC", "upper")
assert_true(lower("ABC") == "abc", "lower")
assert_true(substring("abcd", 1, 3) == "bc", "slice")
assert_true(replace("aaaaa", "aa", "x") == "xxa", "replace")
assert_true(starts_with("abc", "ab") and ends_with("abc", "bc"), "ends")
assert_true(contains("abc", "") and not ends_with("a", "abc"), "edge")
assert_true(join(sort(["b", "aa", "a"]), ",") == "a,aa,b", "string order")
var nums = [3, 1, 2, 1]
assert_true(to_string(sort(nums)) == "[1, 1, 2, 3]", "sort")
assert_true(reverse(nums)[3] == 3 and nums[0] == 3, "copy")
assert_true(len_of(unique(nums)) == 3, "unique")
assert_true(max_list(nums) == 3, "max")
assert_true(flatten([1, [2, [3]]])[2] == 3, "flatten")
insert(nums, 1, 42)
assert_true(remove(nums, 1) == 42 and len_of(nums) == 4, "remove")
assert_true(index_of(nums, 2) == 2, "index")
assert_true(map(nums, double_it)[0] == 6, "map")
assert_true(len_of(filter([-1, 2], positive)) == 1, "filter")
assert_true(reduce(nums, add_values, 5) == 12, "reduce")
assert_true(all([], positive) and not any([], positive), "empty predicates")
assert_true(find([-1, 3], positive) == 3, "find")
assert_true(len_of(zip([1,2], [3])) == 1, "zip")
assert_true(enumerate(nums)[2][0] == 2, "enumerate")
seed(42)
var shuffled = shuffle(nums)
seed(42)
assert_true(to_string(shuffled) == to_string(shuffle(nums)), "seed")
assert_true(choice([7]) == 7 and uniform(2, 3) >= 2, "random")

var dict = Map()
var other = Map()
for i in range(0, 100) then dict.put(dict, i * 8, i) end
for i in range(0, 100) then assert_true(dict.get(dict, i * 8) == i, "rehash") end
dict.put(dict, "name", null)
assert_true(dict.has(dict, "name") and not other.has(other, "name"), "missing vs null")
dict.put(dict, "name", 3)
assert_true(dict.size == 101 and dict.get(dict, "name") == 3, "update")
assert_true(dict.delete(dict, "name") and len_of(dict.keys(dict)) == 100, "delete")
var seen = Set()
seen.add(seen, "key")
assert_true(not seen.add(seen, "key") and seen.has(seen, "key"), "set")
var stack = Stack()
stack.push(stack, 1)
stack.push(stack, 2)
assert_true(stack.pop(stack) == 2 and stack.peek(stack) == 1, "stack")
var queue = Queue()
queue.enqueue(queue, 1)
queue.enqueue(queue, 2)
assert_true(queue.dequeue(queue) == 1, "queue")
queue.enqueue(queue, 3)
assert_true(queue.dequeue(queue) == 2, "FIFO")
var deque = Deque()
deque.push_back(deque, 2)
deque.push_front(deque, 1)
assert_true(deque.pop_front(deque) == 1 and deque.pop_back(deque) == 2, "deque")
var pq = PriorityQueue()
for n in [5, 2, 9, 1, 3] then pq.push(pq, n, n) end
for n in [1, 2, 3, 5, 9] then assert_true(pq.pop(pq) == n, "min heap") end
print("test_stdlib_collections.arc passed")
