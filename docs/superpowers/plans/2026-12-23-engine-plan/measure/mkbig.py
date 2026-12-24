# Adds BIG100 and BIG200 to a copy of Resources: square maps of ground tile 16 and no props
# (10,000 and 40,000 tiles), for timing map loads and the ground's draw (phases 13, 31, 37).
# usage: python mkbig.py RESOURCES_COPY
import sys

root = sys.argv[1]
for n in (100, 200):
    ground = "\n".join(",".join(["16"] * n) for _ in range(n)) + "\n"
    props = "\n".join(",".join(["-1"] * n) for _ in range(n)) + "\n"
    open(f"{root}/maps/BIG{n}_ground.csv", "w").write(ground)
    open(f"{root}/maps/BIG{n}_props.csv", "w").write(props)
print("wrote BIG100 and BIG200 in", root + "/maps")
