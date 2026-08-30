import pandas as pd, matplotlib.pyplot as plt
s = pd.read_csv("summary.csv")
plt.scatter(s["mean"], s["sd"], c=s["categoryNow"], cmap="tab10", s=60)
for _, r in s.iterrows():
    plt.annotate(f"{r['hole']}", (r["mean"], r["sd"]), fontsize=6)
plt.xlabel("mean equity"); plt.ylabel("sd across runouts")
plt.savefig("mean_vs_sd.png", dpi=120)